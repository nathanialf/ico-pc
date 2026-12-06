/* rd_sheet_fold_draw.h: a run of stacked additive sheets drawn as one draw
 * (a reversible item: docs/port/RENDER_PERF_3.md, "The boat's stacked sheets
 * folded").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced 3040 x 1440) the boat
 * cutscene draws 21 stacked additive fog sheets of one 64 x 64 texture in
 * one run of list 5: 26 to 27 M depth-passing fragments a picture over a
 * 4.38 M pixel target.  One draw that sums the layers a pixel shades each
 * pixel once, its layers' taps in one fragment.
 *
 * The run (rd_sheet_price.h's finder, rd_sp_scan over rd__walk): consecutive
 * list 4-6 MESH commands on SCENE drawn as Cs FIX + Cd (ABE, no PABE, no
 * DATE, no PRIM.AA1, COLCLAMP), textured, one texture and texture function,
 * only state between them; the frame's longest.  A member is folded where
 * it is a prelit mesh (normal_c) in the region or no-test clip mode, no
 * alpha test, no Z write, every colour channel written, the run's sampler
 * (one level, no GS levels, no pack replacement), and every corner of every
 * triangle it draws at its GS position (vu1ref_region_position, the 12.4
 * grid); a member that is not stays drawn as today (the sum is the same in
 * any order: rd_sheet_fold.h).
 *
 * The gate (rd_sfd_gate): at least RD_SFD_MIN_LAYERS folded layers, the
 * layers' GS boxes summing to at least RD_SFD_OVERLAP times their union,
 * and the union at least half the target's GS area; otherwise today's draws.
 *
 * The draw (sheet_fold_ps, port/shaders/sheet_fold.hlsl, in the slot
 * RD_FS_ADR_FOLD): at the first folded member the replay reaches, inside the
 * fog's read-only depth pass (rd_fog_ro.h: SCENE's depth bound read-only, so
 * the draw samples it), one fullscreen draw over the members' scissor,
 * blended ONE / ONE, depth test ALWAYS, no depth write; t3 the layer table
 * (RGBA32_UINT, planned and uploaded before the replay's passes): per layer
 * its GS Z, FIX, depth test, GS box and anchor, per triangle its edges and
 * its colour and STQ planes in GS pixels; then a 32-bit layer mask per tile
 * of RD_SFD_TILE_GS GS pixels.  Outside that pass the run is drawn as today.
 *
 * Exactness.  The arithmetic is the GS's per layer (rd_sheet_fold.c); the
 * coverage and the planes are evaluated in float from the CPU's corners
 * where the rasteriser interpolates its own: not byte-exact.  Held to the
 * measured picture: within 2 levels at every pixel on the lavapipe frames,
 * and at start-up its self-test (RD_CHECK_SHEET_FOLD) draws a synthetic
 * stack layer by layer against the fold, every byte within 2 levels, or
 * the unit stays off.  A reversible item, off by default in any build
 * (RD_SHEET_FOLD_DEFAULT: the Pixel's 157 ms boat).
 *
 * Switch (tests only, no config key): ICO_RD_SHEET_FOLD=0|1|held: 1 on
 * without the self-test, held behind its self-test (run at start-up, on
 * where it passes).  Counted: the 10 s line
 * "sheet fold: ..." (groups folded, members, refusals by reason).  The rc
 * bench's rows RD_BENCH_S_SHEET_FOLD_ON / _OFF (the scene family) force it
 * either way and count the members folded in g_rdPerf.rowReplaced. */
#ifndef PORT_RENDER_RD_SHEET_FOLD_DRAW_H
#define PORT_RENDER_RD_SHEET_FOLD_DRAW_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RD_SHEET_FOLD_DEFAULT
/* off in a release candidate and in a release: on the Pixel 4 XL the fold
   (its self-test passed) took the boat's two heavy frames to 157 and 161 ms
   a picture against 33 to 34 ms drawn as today (docs/port/RENDER_PERF_3.md,
   "The boat's stacked sheets folded"); only the bench's rows and the tests'
   switch (ICO_RD_SHEET_FOLD=1|held) take it */
#define RD_SHEET_FOLD_DEFAULT 0
#endif

#define RD_SFD_MAX_LAYERS 32u /* layers a fold holds (the mask's bits) */
#define RD_SFD_MAX_TRIS 16u   /* triangles a layer holds */
#define RD_SFD_TRI_TEXELS 8u  /* table texels a triangle */
#define RD_SFD_HEAD_TEXELS 3u /* table texels before a layer's triangles */
#define RD_SFD_TABLE_W (RD_SFD_HEAD_TEXELS + RD_SFD_MAX_TRIS * RD_SFD_TRI_TEXELS)
#define RD_SFD_MAX_TILE_ROWS 64u
#define RD_SFD_TABLE_H (RD_SFD_MAX_LAYERS + RD_SFD_MAX_TILE_ROWS)
#define RD_SFD_TILE_GS 16.0 /* the mask's tile, GS pixels a side (at least) */
#define RD_SFD_MIN_LAYERS 8u
#define RD_SFD_OVERLAP 4.0

/* ------------------------------------------------------------ the pure part */

/* the gate's verdicts */
enum {
    RD_SFD_WHY_TAKEN = 0,
    RD_SFD_WHY_LAYERS,  /* fewer than RD_SFD_MIN_LAYERS folded layers */
    RD_SFD_WHY_OVERLAP, /* the boxes sum to less than RD_SFD_OVERLAP times their union */
    RD_SFD_WHY_UNION,   /* the union under half the target */
    RD_SFD_WHY_COUNT
};

/* the gate on n layers whose boxes sum to sum, union uni, target area tgt */
int rd_sfd_gate(uint32_t n, double sum, double uni, double tgt);
/* the same with the overlap rule dropped where sabotage (the test's twin) */
int rd_sfd_gate_form(uint32_t n, double sum, double uni, double tgt, bool sabotage);
const char *rd_sfd_why_text(int why);

/* one triangle's 8 table texels (32 words): corners xy (GS pixels from the
   layer's anchor), their values v (R, G, B, S, T, Q); false where it covers
   no area (nothing written) */
bool rd_sfd_tri(const double xy[3][2], const double v[3][6], uint32_t out[32]);

/* ICO_RD_SHEET_FOLD's words: -1 unset, 0, 1, 3 held (env NULL reads the
   environment) */
int rd_sfd_env(const char *env);

/* ------------------------------------------------ the renderer's part */

struct Replay;

/* the bench's candidates: the frame has a run of at least 4 (the finder
   alone; the gate decides at the replay) */
bool rd__sfd_frame_has(const RdFrame *f);
/* rd_upload.c rd__estimate_ring: the replay's fold planned (the run found,
   its table built on the CPU); the ring bytes its upload takes */
uint64_t rd__sfd_ring_bytes(const RdFrame *f, int keep);
/* rd_upload.c, outside any pass: the planned table into its texture */
void rd__sfd_upload(void);
/* rd_replay_vu.c doVuDraw: true where the command is a folded member (not
   drawn: the fold's draw made at the first) */
bool rd__sfd_vu(struct Replay *r, const RdFrame *f, const RdCmd *c);
/* the bench's rows: 1 on, 0 off, -1 the run's own state */
void rd__sfd_force(int v);
bool rd__sfd_on(void);
/* the start-up self-test (RD_CHECK_SHEET_FOLD, rd_sheet_fold_check.c):
   false where it ran and did not pass; rd__sfd_held: the default waits on
   it; rd__sfd_verdict: its result (1 passed, 0 failed, -1 not run) and
   words, logged; rd__sfd_folded_count: the folds drawn so far */
bool rd__sfd_selftest(void);
bool rd__sfd_held(void);
void rd__sfd_verdict(int verdict, const char *words);
uint64_t rd__sfd_folded_count(void);
/* the last fold drawn: its pass (true: a read-only pass begun for it, false:
   the fog's own), its texture's levels and its sampler's words (one level,
   trilinear or anisotropic): the self-test's line names the form it ran */
void rd__sfd_last_form(bool *began, uint32_t *levels, const char **sampler);
/* the 10 s line (rd_lamps.c's lines): runs folded, refusals by reason;
   nothing when there were none */
void rd__sfd_line(void);
/* the module by slot (rd_adreno_rows.c rd__adreno_fs_name), its
   destruction (rd__adreno_shutdown) */
const char *rd__sfd_fs_name(int fs);
void rd__sfd_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
