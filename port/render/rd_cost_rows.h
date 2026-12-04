/* rd_cost_rows.h: the rc bench's rows that name what a fixed cost is
 * (port/render/rd_cost_rows.c; docs/port/RENDER_PERF_2.md, "List 0's raster and depth cost"):
 *   - the fog's table sprite: its draw left out with its pass, its table's copy and the crack
 *     fill it arms kept (rd_replay.c doFog), or drawn under a one-pixel scissor (every pixel
 *     but one left out, all else as drawn); with "the fog's table sprite not drawn" (the stub
 *     and the crack fill gone) and "the crack fill off" these split its cost into its pixels,
 *     the pass break its depth read makes, and the crack fill;
 *   - the DATE snapshot: its copy and its pass not drawn, SCENE's pass left open
 *     (rd_date_cut.c rd__date_snapshot; the snapshot the replay before took read again), where
 *     "the DATE snapshots' copies not drawn" ends SCENE's pass all the same.
 * Priced rows only (the picture may change); set by the bench for a variant and put back. */
#ifndef PORT_RENDER_RD_COST_ROWS_H
#define PORT_RENDER_RD_COST_ROWS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RD_CR_FOG_DRAWN = 0, /* as it is */
    RD_CR_FOG_NO_DRAW,   /* the sprite's draw left out; its pass, the copy, the crack fill kept */
    RD_CR_FOG_ONE_PIXEL  /* the sprite under a one-pixel scissor */
};

/* the fog's table sprite's form now (RD_CR_FOG_*); the bench's: -1 back */
int rd__cost_rows_fog(void);
void rd__cost_rows_fog_force(int v);
/* the DATE snapshot's pass not drawn now; the bench's: 1 on, -1 back */
bool rd__cost_rows_date_skip(void);
void rd__cost_rows_date_force(int v);
/* the times a form was taken since the last call (the rows' words) */
unsigned rd__cost_rows_taken(void);
void rd__cost_rows_note(void);

#ifdef __cplusplus
}
#endif

#endif
