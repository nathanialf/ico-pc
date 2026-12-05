/* rd_sheet_price.h: the rc bench's price of folding a run of stacked
 * additive sheets into one draw (port/render/rd_sheet_price.c;
 * docs/port/RENDER_PERF_3.md, "The boat's stacked sheets, priced").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced 3040 x 1440) the boat
 * cutscene draws 21 stacked additive fog sheets, one 64 x 64 texture, in
 * one run of list 5 (worst-42-4436: commands 5:212 to 5:432): 26 to 27 M
 * depth-passing fragments a picture over the 4.38 M pixel target.  A fold
 * (one draw that sums the layers) would shade 4.4 M fragments, each doing
 * up to 21 texture reads and a depth read.  Whether that is cheaper on the
 * phone's GPU is not known, so these rows price it before it is built.
 *
 * The run, by rule (rd__sprice_plan, on the CPU at the bench's plan): the
 * frame's state walked (rd__walk); a member is a list 4 to 6 MESH on SCENE
 * drawn as Cs FIX + Cd (ABE, no PABE, no DATE, no PRIM.AA1, COLCLAMP 1),
 * textured; a run is consecutive members of one list with one texture and
 * one texture function and no other action between them (state commands
 * only); the frame's longest run of at least RD_SP_MIN members is taken
 * (the first of equal length).
 *
 * The rows (the adreno family, run only where the host's ROWS names them:
 * ROWS=sheet_fold; each priced, the picture changes; each counts the run's
 * members it replaced or changed in g_rdPerf.rowReplaced):
 *   KNOCK    the run not drawn: the upper bound of any gain
 *   N1..N21  the run replaced by one full-target draw through
 *            adreno_fold_ps (port/shaders/adreno_probe.hlsl) at the first
 *            member, in its pass and with its depth attached (test ALWAYS,
 *            no write), blended ONE / ONE: N bilinear taps of the run's
 *            texture at N affine maps of the pixel, each floored as the
 *            GS's premultiplied term, summed; N = 1, 6, 12, 21
 *   Z6, Z21  as N6 and N21 plus one load of SCENE's depth and N compares;
 *            drawn only where the pass is the fog's read-only depth pass
 *            (rd_fog_ro.h: the depth bound read-only, so the draw may
 *            sample it); elsewhere the run is still left out and the line
 *            says no draw was made
 *   TEX1     the run drawn as today with its texture a 1 x 1 one (the
 *            renderer's dummy): the texture read's share of today's cost
 *   NOBLEND  the run drawn as today with ABE off: the blend's share (the
 *            members then take the unblended entries' keys)
 * so KNOCK against the baseline is all the run costs, N_k against KNOCK
 * what one full-target draw of k taps costs in its place, Z_k against N_k
 * the depth read and the compares, TEX1 and NOBLEND against the baseline
 * the texture's and the blend's shares of today's draws.
 *
 * Sites (one call each): rd_bench.c (the off loop, switchSet, the
 * candidates, the marks), rd_replay_vu.c doVuDraw (rd__sprice_vu after the
 * rc bench's other skips; rd__sprice_tex after the draw's set-up),
 * rd_adreno_rows.c (rd__adreno_list, rd__adreno_state, rd__adreno_probe_due:
 * NOBLEND's ABE put back where the run ends; the module's name and its
 * destruction).  Every hook is one test of the row in force (-1 outside
 * the bench's variants): nothing runs in play, and the module is made at
 * the first fold draw.  Each row logs once a frame when it took effect:
 * `rd: sheet price: <row>: <what> (the rc bench's row; replay R; reported
 * once a frame)`.  No config key, no player setting. */
#ifndef PORT_RENDER_RD_SHEET_PRICE_H
#define PORT_RENDER_RD_SHEET_PRICE_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;
struct DrawSetup;

#define RD_SP_MIN 4u /* members a run needs */

enum {
    RD_SP_KNOCK = 0,
    RD_SP_N1,
    RD_SP_N6,
    RD_SP_N12,
    RD_SP_N21,
    RD_SP_Z6,
    RD_SP_Z21,
    RD_SP_TEX1,
    RD_SP_NOBLEND,
    RD_SP_ROWS
};

/* ------------------------------------------------------------ the pure part */

/* whether a command under state st (after it) in list l is a member, scene
   SCENE's target id */
bool rd_sp_member(int l, const RdCmd *c, const RdStateBlock *st, uint32_t scene);

/* the run finder fed command by command (rd__walk's order) */
typedef struct RdSpScan {
    uint32_t scene;
    /* the open run */
    int list;
    uint32_t first, last, n, tex;
    uint8_t texFn;
    bool open;
    /* the longest so far */
    int bestList;
    uint32_t bestFirst, bestLast, bestN, bestTex;
} RdSpScan;

void rd_sp_scan_reset(RdSpScan *s, uint32_t scene);
void rd_sp_scan_cmd(RdSpScan *s, int l, uint32_t i, const RdCmd *c, const RdStateBlock *st);
/* the run ended at the walk's end; false where no run has RD_SP_MIN members */
bool rd_sp_scan_end(RdSpScan *s);

/* row k's name ("" past them; under 96 bytes), its taps (0 none), whether
   it reads the depth */
const char *rd__sprice_name(int k);
uint32_t rd__sprice_taps(int k);
bool rd__sprice_depth(int k);

/* ------------------------------------------------ the renderer's part */

/* the bench's plan of a frame: its run found (the threads idle) */
void rd__sprice_plan(const RdFrame *f);
/* whether row k is offered on the planned frame */
bool rd__sprice_offer(int k);
/* the row in force for the next replays (-1 none) */
void rd__sprice_force(int k);
int rd__sprice_forced(void);

/* doVuDraw, after the rc bench's other skips: true where the command is
   not drawn (KNOCK, N*, Z*: the fold's draw made at the first member);
   NOBLEND: the member's ABE turned off (put back by rd__sprice_end) */
bool rd__sprice_vu(struct Replay *r, const RdFrame *f, const RdCmd *c);
/* doVuDraw after its set-up: TEX1 binds the dummy for a member */
void rd__sprice_tex(const RdCmd *c, struct DrawSetup *ds);
/* NOBLEND's walk: at list l's start (st the walk's state), after a state
   command c was applied to st, and before every action c (st NULL: the
   one the member's hook saw) */
void rd__sprice_list(int l, RdStateBlock *st);
void rd__sprice_state(const RdCmd *c, RdStateBlock *st);
void rd__sprice_action(const RdCmd *c);

/* the fold's module by slot (rd_pipeline.c through rd__adreno_fs_name), its
   destruction (rd__adreno_shutdown) */
const char *rd__sprice_fs_name(int fs);
void rd__sprice_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
