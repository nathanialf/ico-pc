/* rd_fold_dead.h: list 11's dead last sprites, left out where the fades
 * fold is refused (port/render/rd_fold_dead.c; docs/port/RENDER_PERF_3.md,
 * "The letterboxed first room, accounted").
 *
 * Where the fades fold (rd_fades_fold.c) cannot apply list 11's last run of
 * full-frame lerps in the reduction (two steps between levels on a row: a
 * cutscene's fade beside the brightness step), the run is drawn into SCENE
 * in a pass of its own.  Its first sprite in the letterboxed cutscenes is the
 * game's dim at As 0: a lerp of factor 0, whose colour is SCENE's own
 * ((Cs - Cd) * 0 >> 7 + Cd = Cd under the GS's floor; Cs * 0 + Cd * 1 under
 * the fixed-function blender), so it writes nothing but SCENE's alpha (and a
 * Z write the run's own rule makes dead, rd_fades_fold.c), and the next
 * sprite, the brightness over the whole frame, writes every texel's alpha
 * again.  Such a sprite is drawn for nothing.
 *
 * The rule (rd__fold_dead_mask), on the run as the fold's plan read it (each
 * sprite into SCENE, untextured, one colour, a lerp of factor k <= 0x80, the
 * colour mask whole, no alpha test that can fail, no DATE, no AA1, no Z test,
 * the scissor the whole target, every column and either every row (side 0)
 * or a bar from the top (1) or to the bottom (2), the bars of one height):
 * sprite m is dead when
 *   - its colour leaves SCENE's colour as it was (k 0), or a later sprite of
 *     the run at k 0x80 covers its rows (that one stores Cs whatever Cd was),
 *   - and a later sprite of the run covers its rows (it writes the alpha of
 *     every texel of them again: the run's sprites write As whatever SCENE's
 *     alpha held, none reads it: LERP As and LERP FIX take the source's alpha
 *     or FIX).
 * A later sprite covers m's rows when it covers every row (side 0) or is the
 * same bar (the same side, the same height by the plan's rule).  Nothing
 * reads SCENE between the run's sprites, so the texels after the run are the
 * same with m left out.
 *
 * Switch: on by default (the rule is exact by construction; the lavapipe
 * A/B in RENDER_PERF_3 shows the same bytes); ICO_RD_FOLD_DEAD=0 draws them
 * (the tests' way, no config key), =sabotage takes every factor-0 sprite even
 * with no later sprite over its rows (the unit test's twin, which must
 * differ).  The bench (rc) has a row pair, on and off, each counting the
 * sprites it changed in g_rdPerf.rowReplaced. */
#ifndef RD_FOLD_DEAD_H
#define RD_FOLD_DEAD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* why a run's sprite stays drawn (the stats and the 10 s line) */
enum {
    RD_FOLD_DEAD_KEPT_COLOUR = 0, /* its colour changes SCENE (k between 0 and 0x80, not covered) */
    RD_FOLD_DEAD_KEPT_ALPHA,      /* no later sprite of the run writes its rows' alpha again */
    RD_FOLD_DEAD_KEPT_COUNT
};

/* the run's n sprites in draw order (n <= 32): k[i] the lerp's factor, side[i]
 * 0 every row, 1 a bar from the top, 2 a bar to the bottom; sabotage: the
 * alpha test left out.  Returns the dead sprites' bits; kept[] (may be NULL)
 * gains each other sprite's reason. */
uint32_t rd__fold_dead_mask(const uint8_t *k, const uint8_t *side, uint32_t n, bool sabotage,
                            uint32_t kept[RD_FOLD_DEAD_KEPT_COUNT]);

/* the switch: 1 on (the default), 0 off, 2 sabotage; the bench's override
 * (-1 none, 0 off, 1 on) */
int rd__fold_dead_mode(void);
void rd__fold_dead_bench(int force);

/* the bench: whether frame f's list 11 holds a factor-0 lerp on SCENE (the
 * rows are offered there; each counts the sprites it changed) */
struct RdFrame;
bool rd__fold_dead_frame_has(const struct RdFrame *f);

/* counters: a replay's number of dead sprites left out, the run's kept ones by reason */
/* (dead: the rule's sprites, left: whether they were left out; under a
 * bench row g_rdPerf.rowReplaced gains dead, on or off) */
void rd__fold_dead_count(uint32_t dead, bool left, const uint32_t kept[RD_FOLD_DEAD_KEPT_COUNT]);
/* the 10 s window line ("window: fold dead: ...") and the replay tool's stats */
void rd__fold_dead_line(void);
int rd__fold_dead_stats_text(char *out, size_t cap);

#endif
