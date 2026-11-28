/*
 * port/render/rd_vis_cost.h
 *
 * What the scene draws' visibility test (rd_vis.c, docs/port/RENDER.md
 * "Culling") costs the render thread, and the 10 s line that says it on the
 * player's own frames.  The test's plane checks stop at the early verdict
 * (rd_vis.h rd__vis_every_corner: KEEP decided once every side has a corner
 * on its inner side), so the corners worked out a picture against those the
 * full test works out is the work the early verdict left out; the walks'
 * own time is the culler's whole cost (the CPU phases line's "upload
 * cull").  The line also gives the render thread's core and its clock in
 * the block, and whether a performance hint session is in force, so that a
 * log shows the work and the clock it ran at side by side:
 *
 *   window: render CPU: the culler 0.45 ms a picture over 172 pictures, its
 *   bounds 2134 corners worked out a picture of the full test's 11820 (9686
 *   left out after a kept verdict); the render thread on core 7 at 905 MHz
 *   in the block; performance hints off (no session: the start's line says
 *   why); the box proofs 140 of 280 asked worked out a picture
 *
 * (the last clause only where a VU draw asked for a proof)
 *
 * rd_vis_cost_take is called on the game thread (window_perf_hint.c, the
 * 10 s block), the sums are added on the render thread at each walk's end.
 */
#ifndef ICO_RENDER_RD_VIS_COST_H
#define ICO_RENDER_RD_VIS_COST_H

#include <stddef.h>
#include <stdint.h>

#include "rd_walk_cost.h" /* the walk's own clauses */

typedef struct RdVisCost {
    uint64_t walks;      /* rd__vis_frame walks (one a replayed picture) */
    uint64_t corners;    /* the corners worked out over them */
    uint64_t cornersAll; /* the corners the full test works out */
    double ms;           /* the walks' time in all */
    /* the VU draws' box proofs asked for (the discard-free twins' and the
     * one-pass blend's, rd_replay_vu.c doVuDraw) and worked out (once a
     * draw where both ask) */
    uint64_t proofsAsked, proofs;
    RdWalkCost w; /* the walk's counts (rd_walk_cost.h), their clauses last */
} RdVisCost;

/* The sums since the last take (the walk's too), then zeroed (any thread) */
void rd_vis_cost_take(RdVisCost *out);

enum {
    RD_VIS_COST_HINT_NONE = 0, /* no performance hints on this system */
    RD_VIS_COST_HINT_OFF,      /* none in force (refused, or not made) */
    RD_VIS_COST_HINT_ON        /* a session reported the block's pictures */
};

typedef struct RdVisCostLine {
    RdVisCost c;
    int core;       /* the render thread's core, -1 not known */
    double coreMhz; /* its average clock in the block, 0 not sampled */
    int hint;       /* RD_VIS_COST_HINT_* */
    double hintTargetMs, hintCpuMs, hintGpuMs;
    unsigned hintReports;
} RdVisCostLine;

/* The line after "window: " (above); the length snprintf gives */
size_t rd_vis_cost_text(const RdVisCostLine *l, char *out, size_t cap);

#endif /* ICO_RENDER_RD_VIS_COST_H */
