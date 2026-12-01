/* rd_aa0_rows.h: the softening's SCENE into AA0 by the area box in two
 * steps, its rows into ROWS then AA0's column of them (port/render/rd_aa0_rows.c;
 * port/shaders/aa0_rows.hlsl; docs/port/RENDER_PERF_2.md, "The softening's
 * decimation in two steps").
 *
 * Why.  gsb_antiAlias's first sprite (rd_post.c postAaDownsample, list 10)
 * reads SCENE into AA0 by the area box above 1x.  On the Pixel 4 XL's play
 * (SCENE 3042 x 1440 at 3.75 x 3.214, AA0 408 x 256, steps 240 x 206) the
 * build draws it by sprite_a1x_fixed_240x206_ps: 72 loads a texel at fixed
 * offsets, 104 448 texels, 7.5 M loads.  The rc47 bench there: the
 * decimation not drawn -4.9 / -6.3 ms (play3, hall43), the same draw by one
 * bilinear tap -4.6 / -4.8, the composites not drawn -1.6 / +0.4.  So the
 * cost is the 72 loads a texel, not the pass or the target.  Each AA0
 * texel's window starts 7.5 SCENE texels from its neighbour's: the four
 * lanes of a 2 x 2 quad (and a wave's 64) load texels 7.5 and 6.4 apart at
 * every load, no two in one cache line or tile, for each of the 72 (an
 * inference from the addressing; the bench measures it).
 *
 * What.  The box is a row sum rounded per SCENE row, then a column sum of
 * those (every form of sprite_a1x_form_ps):
 *   R'(c, y) = (16 sum_k(wx_c[k] SCENE(x_k, y)) + Dx / 2) / Dx
 *   t(c, r)  = (sum_j(wy_r[j] R'(c, y_j)) + 8 Dy) / (16 Dy)
 * R' depends on AA0's column c and SCENE's row y only.  Pass A
 * (aa0_rows9_ps or aa0_rows13_ps, behind fx_rect_vs) draws R'(c, y) for
 * every c of AA0 and y of SCENE into ROWS (RGBA16F, R' - 2040 exact: 408 x
 * 1440 on the phone, 9 loads a texel at fixed offsets, the lanes of a quad
 * on two rows and two columns 7.5 apart); then AA0's own draw is turned to
 * aa0_col8_ps or aa0_col13_ps (the decimation's key, its fixed-function
 * state, the form's twin: rd_a1x_form.c), which reads its column of ROWS at
 * immediate offsets (8 loads a texel at play, a quad's lanes on adjacent
 * columns).  ROWS is bound at t2, the DATE snapshot's slot (a dummy in this
 * draw), SCENE stays at t1: an entry other than the column's reads SCENE as
 * before, so a draw the column does not take still draws the same picture.
 *
 * Exact.  The column's y (its c16y from the interpolated UV, the y box, the
 * row weights) is sprite_a1x_form_ps's statement for statement in the same
 * draw.  The x of column c comes from the CPU: c16x(c) = (A + B c) >> 14,
 * A and B fitted to the reference's own sample point, floor(16 W uv(c) +
 * 0.5) with uv(c) the sprite's U interpolated at c's centre, gs_uv_norm's
 * words (DrawCB tex.z, scale.z) and W SCENE's width, checked at every
 * column the sprite covers: equal, and the reference's argument at least
 * RD_AA0_ROWS_MARGIN of a 16th from a rounding edge, so no rounding of its
 * interpolation can move it (at the phone's 3.75 the points are whole 16ths:
 * 0.5 from an edge).  Otherwise refused, drawn in one pass.  Then every R'
 * is the one the reference adds, ROWS holds it exactly, and the column
 * adds them in the same integers: the same bytes (the CPU model
 * rd_aa0_rows_test against the box of above1x_ref.c; the start-up
 * self-test on the device).
 *
 * Defaults: on in a release candidate (ICO_RC_TOOLS) behind its self-test;
 * off in a release (no device-table column: a ruling turns it on);
 * off for a start after a lost one (ICO_LOSS_ROW).  ICO_RD_AA0_ROWS=0|1|
 * sabotage|leak (the tests' word, no config key); sabotage draws the
 * self-test's rows one column's sample point off, so it must refuse; leak
 * is on, but not held off in the aa0 pairs' and quads' self-tests, which
 * run after this unit's (rd_start_checks.h): its column then takes their
 * arms' decimation and they must refuse (rd_aa0_rows_later_checks).  The rc bench's
 * row draws the decimation the other way (rd_bench.c). */
#ifndef PORT_RENDER_RD_AA0_ROWS_H
#define PORT_RENDER_RD_AA0_ROWS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;
struct DrawSetup;
struct IcoDrawCB;
struct IcoSpriteVertex;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_AA0_ROWS_DEFAULT 1
#else
#define RD_AA0_ROWS_DEFAULT 0
#endif

/* the least distance of the reference's floor argument from a rounding
   edge, in 16ths of a SCENE texel (its interpolation's error is about
   0.003 a ulp of uv there) */
#define RD_AA0_ROWS_MARGIN (1.0 / 32.0)
/* the fit's fraction bits: c16x = (A + B c) >> RD_AA0_ROWS_SHIFT */
#define RD_AA0_ROWS_SHIFT 14
/* R' - this in ROWS (aa0_rows.hlsl AA0_ROWS_BIAS) */
#define RD_AA0_ROWS_BIAS 2040

/* why a decimation was drawn in one pass (the 10 s line, --stats) */
enum {
    RD_A0R_WHY_NONE = 0, /* in two */
    RD_A0R_WHY_OFF,      /* off, the bench, the self-test failed or not run */
    RD_A0R_WHY_FORM,     /* another form forced (the bench), sprite_a1x_ps off, one tap */
    RD_A0R_WHY_STATE,    /* not the decimation's state (DATE, a target, a crop of AA0, AA1) */
    RD_A0R_WHY_STEPS,    /* steps no window holds (the box at most 13 taps an axis) */
    RD_A0R_WHY_MAP,      /* the fit: a sample point near a rounding edge, a range, a shape */
    RD_A0R_WHY_PIPE,     /* the rows' pipeline */
    RD_A0R_WHY_MEMORY,   /* ROWS or its group */
    RD_A0R_WHY_NOTE,     /* armed, its rows drawn, but the draw's words not the fit's */
    RD_A0R_WHY_COUNT
};

const char *rd__aa0_rows_why_text(int why);

/* the reference's mapping of a sprite's columns (the CPU's fit) */
typedef struct RdAa0RowsMap {
    /* the sprite's two x ends in GS pixels after XYOFFSET (fragment c's
       centre is at c: rd_replay.c rd__frame_group_ex's origin.zw) and their
       U in GS texels */
    double xl, ul, xr, ur;
    float texz, scalez; /* gs_uv_norm's words (DrawCB tex.z, scale.z) */
    uint32_t srcW;      /* SCENE's texture width (the shader's GetDimensions) */
    uint32_t dstW;      /* AA0's texture width (ROWS') */
} RdAa0RowsMap;

typedef struct RdAa0RowsFit {
    int32_t a, b;
    double margin; /* the least distance from a rounding edge seen */
    int32_t at;    /* where it failed, or the margin's column */
} RdAa0RowsFit;

/* pure: A and B, RD_A0R_WHY_NONE, or RD_A0R_WHY_MAP */
int rd__aa0_rows_fit(const RdAa0RowsMap *m, RdAa0RowsFit *out);
/* pure: the windows for steps (sx << 12 | sy): 9 or 13 across, 8 or 13
   down; false where none holds the box */
bool rd__aa0_rows_windows(uint32_t steps, int *wx, int *wy);
/* pure: (A + B c) >> RD_AA0_ROWS_SHIFT as the shader computes it */
int32_t rd__aa0_rows_c16(int32_t a, int32_t b, int32_t c);

/* ICO_RD_AA0_ROWS: -1 unset, 0, 1, 2 sabotage, 3 leak */
int rd__aa0_rows_env(void);
bool rd__aa0_rows_asked(void);
/* asked (or the bench's variant) and the self-test passed */
bool rd__aa0_rows_on(void);
/* the bench: 0 off, 1 on (behind the self-test), -1 back */
void rd__aa0_rows_force(int v);
/* the force in place (-1 none): the aa0 pairs' and quads' self-tests hold
   the two steps off for their arms and give this back after (their arms
   are the box by sprite_a1x_ps; the rows' column takes the decimation
   before every other form, rd_a1x_form.c rd__a1x_form_note) */
int rd__aa0_rows_forced(void);
/* A later self-test's arms (the aa0 pairs', the quads'): the two steps held
   off for them (the force 0; nothing under the tests' leak); *was the force
   to give back (rd__aa0_rows_hold_end) and *two the decimations drawn in two
   steps so far.  rd__aa0_rows_hold_end: the force given back; true where
   the two steps drew a decimation since the hold began (the arms then did
   not draw their own form: the check must refuse) */
void rd__aa0_rows_hold_begin(int *was, uint64_t *two);
bool rd__aa0_rows_hold_end(int was, uint64_t two);
int rd__aa0_rows_test_state(const char **words);

/* the entries' slots and names (rd_pipeline.c keyFsName, rd_a1x_form.c) */
const char *rd__aa0_rows_fs_name(uint32_t fs);
/* the column's form (rd_a1x_form.h RD_A1XF_COL8 or _COL13) made and
   tested */
bool rd__aa0_rows_col_ready(int form);

/* rd_replay.c doScreen, before the draw's pass: where the command is the
   decimation the two steps take, its rows drawn into ROWS (the open pass
   ended) and ds->dateTex set to ROWS; noted for the draw's DrawCB */
void rd__aa0_rows_before(struct Replay *r, struct DrawSetup *ds, const struct IcoSpriteVertex *v,
                         uint32_t n, uint8_t prim, int aa1);
/* rd_a1x_form.c rd__a1x_form_note, the draw's DrawCB final: the column's
   form (RD_A1XF_COL8, RD_A1XF_COL13) where this command's rows were drawn
   for these words, else 0 */
int rd__aa0_rows_take(const struct IcoDrawCB *cb, uint32_t steps);

void rd__aa0_rows_init(void);
void rd__aa0_rows_shutdown(void);
/* rd_start_checks.c RD_CHECK_AA0_ROWS: its modules made and drawn there */
bool rd__aa0_rows_selftest(void);

void rd__aa0_rows_line(void);
/* --stats (rd_replay_tool.c) */
void rd__aa0_rows_text(char *out, size_t size);
void rd__aa0_rows_counts(uint64_t *two, uint64_t *one);

#ifdef __cplusplus
}
#endif

#endif
