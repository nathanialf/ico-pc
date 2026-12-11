/* rd_vtx_price.h: the rc bench's price of the vertex, binning and draw side of SCENE's two big
 * passes (port/render/rd_vtx_price.c; docs/port/RENDER_PERF_3.md, "The vertex and binning side
 * of the big passes, priced").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, a binning tiler: a pass's vertex work runs once to bin
 * and again to render) list 0's pass costs 10.9 ms on the lamps picture (8.0 boat and hall, 7.0
 * the first room), of which its whole fragment work is worth about 3 ms (the l0 price rows) and
 * a one-draw full-size pass's floor about 2.1; SCENE's second pass (the shadow composites, the
 * fog, lists 4-6) 5.3 to 8.  These rows price what is left: the draws, their vertices and
 * triangles, and the pass itself.
 *
 * Which draws.  SCENE's first render pass of a replay (list 0's: lists 0 to 2 and the shadow
 * volumes) and its second (list 3's), noted at the pass's begin (rd_pass_area.c
 * rd__pass_area_begin; the crack fill's pass, begun in rd_crack_fill.c, ends the one open and
 * counts as none, so its draws are not list 3's); a mesh draw is one whose bound vertex shader draws a VU mesh, grid or
 * skinned command (the native draw's, vu_main_vs, the plain path's or a program's own entry:
 * rd__vtxp_vs_is_mesh), the pipeline the draw merge noted last (rd_drawjoin.c rd__dj_bound).
 * Every GPU draw of the two wrappers (rd_occlusion.c rd__replay_draw, rd__replay_draw_indexed)
 * passes the hook; a merged run is one GPU draw.  The rows (RD_VTXP_*), each counting the GPU
 * draws it changed in g_rdPerf.rowReplaced:
 *   TWICE        list 0's pass: each mesh draw with blending off, no stencil and no destination
 *                read drawn again at once, the same pipeline (a repeat of an opaque draw under
 *                GEQUAL or GREATER writes what it wrote: exact by construction, the bench's
 *                picture check holds it): the marginal vertex, binning, raster and fragment cost
 *   TWICE_BARE   list 0's pass: every mesh draw drawn again with colour and depth writes off
 *                (the same depth test; nothing written, the picture the same): the vertex,
 *                binning and raster cost with no colour output
 *   HALF_DRAWS   list 0's pass: every other mesh draw (by its order in the pass) left out
 *   HALF_TRIS    list 0's pass: each mesh draw's first half of its triangles alone (the draw
 *                count kept): with HALF_DRAWS, the triangles' share against the draws'
 *   SPLIT        list 0's pass: each mesh draw of 6 or more triangles as two draws, its first
 *                half then the rest (the same triangles in the same order: exact): the cost of
 *                a draw call by doubling them
 *   EMPTY        list 0's pass with nothing drawn: its clear and store alone
 *   L3_EMPTY     list 3's pass with nothing drawn: its load and store alone
 *   L3_TWICE     list 3's pass: every mesh draw (lists 4-6) drawn again at once, blended ones
                too (none there has blending off on the frames looked at; priced)
 *   L3_TWICE_BARE list 3's pass: as TWICE_BARE over its mesh draws
 * TWICE and SPLIT are exact rows (the picture must be the same bytes); the others priced.  The
 * scene family; selected by ROWS (ICO_RD_BENCH_ROWS) words of the names: every name ends
 * "(vertex price)", so ROWS=vertex_price takes them all.
 *
 * The account (rd_replay_tool --stats, armed by rd__vtxp_account_arm): the last replay's two
 * passes, each with its GPU draws, the index or vertex count submitted and the instances by
 * vertex shader, and the pipeline changes between its draws:
 *   vtx price: SCENE pass 1 (list 0's, colour CLEAR): D draws, I indices, P pipeline changes;
 *   vu_native_prelit_vs D draws I indices; ...
 * Nothing runs in play: every hook first tests the row in force and the account's arm. */
#ifndef PORT_RENDER_RD_VTX_PRICE_H
#define PORT_RENDER_RD_VTX_PRICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RD_VTXP_TWICE = 0,
    RD_VTXP_TWICE_BARE,
    RD_VTXP_HALF_DRAWS,
    RD_VTXP_HALF_TRIS,
    RD_VTXP_SPLIT,
    RD_VTXP_EMPTY,
    RD_VTXP_L3_EMPTY,
    RD_VTXP_L3_TWICE,
    RD_VTXP_L3_TWICE_BARE,
    RD_VTXP_ROWS
};

/* row k's name ("" past them) */
const char *rd__vtxp_name(int k);
/* whether row k is exact (the picture the same bytes) */
bool rd__vtxp_exact(int k);
/* the SCENE pass row k changes: 1 list 0's, 2 list 3's (0 past them) */
int rd__vtxp_pass_of(int k);
/* the row in force (-1 none): the bench's switch */
void rd__vtxp_force(int k);
int rd__vtxp_forced(void);
/* the --stats account armed (rd_replay_tool) */
void rd__vtxp_account_arm(void);

/* the pure rules (the unit test's) */
/* vertex shader vs draws a VU mesh, grid or skinned command */
bool rd__vtxp_vs_is_mesh(uint8_t vs);
/* HALF_TRIS: the count kept of a draw of count indices or vertices (whole triangles, at least
   one where there is one) */
uint32_t rd__vtxp_half_count(uint32_t count);
/* SPLIT: the first draw's count of a draw of count (whole triangles; 0: not split, under 6
   triangles) */
uint32_t rd__vtxp_split_at(uint32_t count);

/* rd_pass_area.c rd__pass_area_begin: a render pass begins on target cid with colour load op
   colorLoad (RhiLoadOp) */
void rd__vtxp_pass(uint32_t cid, int colorLoad);
/* rd_occlusion.c's wrappers: true where the hook drew the draw its own way (or left it out);
   false: the caller draws it as it is */
bool rd__vtxp_draw(RhiCommandList cl, bool indexed, uint32_t count, uint32_t first,
                   int32_t vertexOffset, uint32_t instances);
/* the --stats lines (line 0 and 1: the two passes; "" with nothing counted) */
int rd__vtxp_text(int line, char *out, size_t cap);
/* the try rows' one-draw passes (rd_try_rows.h RD_TR_V124_L0_ONE, _L3_ONE): SCENE's pass
   `pass` (1 list 0's, 2 list 3's, counted as the rows above count them; 0 none) with its first
   GPU draw issued under a one-pixel scissor {0, 0, 1, 1} and every other draw of the pass left
   out (the scissor is the pass's area again at the next pass's begin, rhi.h); each draw counted
   in g_rdPerf.rowReplaced.  The bench's switch alone */
void rd__vtxp_one(int pass);
/* the one-draw rule (pure: the tests): the draw at ordinal ord of SCENE's pass cur under one
   (rd__vtxp_one's): 0 not the row's (drawn as it is), 1 drawn under the one-pixel scissor, 2
   left out */
int rd__vtxp_one_rule(int one, int cur, uint32_t ord);

/* the try rows' turned passes of list 0's pass (rd_try_rows.h RD_TR_V124_ZW_LATE, _ZW_EARLY,
   _ZW_NONE, _B_NONE; rd__tr_l0_drop asked at each draw of SCENE's first pass).  A "ZW pass" is a
   GPU draw bound to a lean entry with a discard that writes depth (the s and a forms: the
   alpha-test split's first pass and the one-pass alpha-tested draw).  ZW_LATE draws each ZW pass
   and at once again with its colour, depth and stencil writes off by the same entry; ZW_EARLY the
   same with the repeat by the entry's early twin (rd_vu_early.h; drawn as it is where the twin's
   module is not made); ZW_NONE leaves every ZW pass out; B_NONE every draw bound to the split's
   second pass (the b form, its entry or its early twin; no depth written).  Each draw turned
   counted in g_rdPerf.rowReplaced.  The bench's switch or the tests' word */
/* the lean form (rd_vu_lean.h RD_VL_FORM_*) of fragment entry slot fs: a lean entry
   (RD_FS_VU_LEAN_ND + 2 form + fba) or a lean entry's early twin (rd_vu_early.h); -1 another */
int rd__vtxp_lean_form(int fs);
/* the rule (pure: the tests): drop (rd__tr_l0_drop's: 1 ZW_NONE, 2 B_NONE, 3 ZW_LATE, 4
   ZW_EARLY), SCENE's pass cur, the bound entry's lean form and its depth write: 0 drawn as it is,
   1 left out, 2 drawn and repeated by its own entry writing nothing, 3 drawn and repeated by its
   early twin writing nothing */
int rd__vtxp_drop_rule(int drop, int cur, int form, bool zwrite);
/* the early twin's slot (RD_FS_VU_EARLY + ez) of lean entry slot fs with a discard (the s, a
   and b forms; a twin's own slot itself), -1 for another entry (pure: the tests) */
int rd__vtxp_early_slot(int fs);

#ifdef __cplusplus
}
#endif

#endif
