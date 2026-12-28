/* rd_drawjoin.h: fewer pipeline binds and fewer bind calls for the GPU
 * draws the render thread records, and the counts that price the other
 * ways there (docs/port/VU1_PROGRAMS.md, "The two-pass runs drawn pass by
 * pass"; docs/port/RHI.md, "The bind cache").
 *
 * The two-pass runs drawn pass by pass.  Without dual-source blending
 * (g_rd.noDual: the Mali-G52 class) the draw merge's run of a lerp or
 * Cd*FIX + Cs draw is two GPU draws over one index list (rd_replay_vu.c
 * rd__replay_vu_flush): its colour pass (mask RGB, blended), then its alpha
 * pass (mask A, blending off, no Z write, a Z test that admits what the
 * colour pass left).  Runs the merge keeps apart because their textures,
 * stream group, DrawCB or scissor differ, or because a run is full, still
 * share both pipelines, so the GPU saw c a c a c a: a pipeline bind a draw.
 * Here a run that follows a run of the same two pipelines and keys in the
 * same pass, with nothing drawn between, has its colour pass drawn at once
 * and its alpha pass held, so the GPU sees c c c a a a: two pipeline binds
 * for the whole stretch.  The held alpha passes are drawn, in their order,
 * before anything else is recorded (the next flush that does not join, and
 * the flush's own end when it is not the merge's: the walk's before any
 * other command, a pass's end, a list's end), each with its own sets,
 * offsets, index list and scissor.
 *
 * Why the picture is the same byte for byte: it is the argument the merge's
 * run of two-pass draws already rests on (VU1_PROGRAMS.md, "The draw merge
 * without dual-source blending"), now over the runs' draws.  The colour
 * passes keep their order among themselves and read nothing an alpha pass
 * writes (no lerp or Cd*FIX + Cs reads the stored alpha; an alpha pass
 * writes no colour, no Z and no stencil); the alpha passes keep their order
 * among themselves, read nothing but the depth, and write a value that is
 * the fragment's own (its texture and DrawCB, not the order).  With Z write
 * off the depth does not move over the stretch, so each alpha pass admits
 * the fragments it admitted after its own colour pass.  With Z write on
 * (GEQUAL, GREATER whose alpha pass takes GEQUAL, ALWAYS) the depth only
 * grows, and the alpha a pixel keeps is the last fragment's at the final
 * depth (under ALWAYS the last fragment's) whether each alpha pass follows
 * its own colour pass or the stretch's last.  Every run of the stretch has
 * the same two keys (so one depth test and write), no destination read, no
 * DATE, no index compaction list.
 *
 * The ways back, each logged: ICO_RD_PASS_JOIN=0 (the tests' A/B: each run's
 * two passes together); a start after one that lost the graphics device
 * (ICO_LOSS_ROW above 0, the loss ladder); the rc bench's variant
 * (rd__dj_bench_force).  ICO_RD_PASS_JOIN_SABOTAGE=drop: the first held
 * alpha pass of every stretch is not drawn (the tests' mutation: a picture
 * must differ).  Nothing changes an index, a buffer's layout, a descriptor's
 * kind, a barrier or a compute write: the same draws with the same bindings,
 * in another order between the colour and the alpha passes.
 *
 * The counts (RdPerfRecord dj*, the 10 s clause "; draw joins: ..." of the
 * window's CPU walk line, rd_replay_tool --stats "stats: draw joins: ..."):
 * the runs joined and the binds that left out; the sets the Vulkan backend
 * bound together (rhi_bind_cache.h rhi_bind_join_enabled) and the binds of
 * a set again with new offsets alone (what per-draw words passed another
 * way would leave out); the pipeline changes whose keys differ in the depth
 * state alone (what dynamic depth state would keep); the bind groups made as
 * one of the two pictures before made them (what groups kept across
 * pictures would not make again). */
#ifndef PORT_RENDER_RD_DRAWJOIN_H
#define PORT_RENDER_RD_DRAWJOIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

struct Replay;

/* the run's passes rd__replay_vu_flush draws (rd_replay_vu.c s_run), its
   index list and table already in the ring and its index buffer set */
typedef struct RdVuPasses {
    uint32_t np; /* 1, or 2: the colour pass and its alpha pass */
    const RhiPipeline *p;
    const RdPipeKeyInt *key;
    const uint64_t *dOff; /* each pass's DrawCB in the ring */
    uint64_t vOff0, bonesOff;
    RdUniform frame;
    RhiBindGroup g1, g2;
    RhiBuffer ib;
    uint64_t ibOff;
    uint32_t first, count;
    RhiRect sc; /* the run's scissor, in force while it draws */
    int post;
    bool cmp; /* the index compaction's list (rd_vu_compact.h): never held */
} RdVuPasses;

/* vuRunTake's flush of the open run before it holds the next draw: the
   flush may hold the run's alpha pass for the next run's join */
void rd__dj_flush_take(struct Replay *r);
/* rd__replay_vu_flush's entry, before anything is drawn: the open run's
   n draws, passes, pipelines, keys, FrameCB, effect and list kind.  The
   held alpha passes are drawn first unless this run joins them */
void rd__dj_enter(struct Replay *r, uint32_t n, uint32_t np, const RhiPipeline *p,
                  const RdPipeKeyInt *key, const RdUniform *frame, int post, bool cmp);
/* the run's passes drawn (or its alpha pass held); ownDraw follows */
void rd__dj_passes(struct Replay *r, const RdVuPasses *v);
/* a run not drawn (rd_replay_vu.c vuRunLost): the held passes drawn now */
void rd__dj_lost(void);

/* on: runs are joined where they can be (the start's choice, or the
   bench's) */
bool rd__dj_batch_on(void);
/* the rc bench (rd_bench.c): 1 on, 0 off, -1 the start's choice again */
void rd__dj_bench_force(int on);

/* the counts' hooks: a pipeline rd__set_pipeline binds (its key, NULL for
   none), a bind group rd_replay.c bindGroup made */
void rd__dj_pipe_note(RhiPipeline p, const RdPipeKeyInt *k);
/* the pipeline noted last and the key it was bound under then (rd_vtx_price.c's draws; one object
   serves several keys where states are set dynamically); false before one with a key */
bool rd__dj_bound(RhiPipeline *p, RdPipeKeyInt *k);
void rd__dj_group_note(uint32_t layout, const RhiBinding *b, uint32_t n);

/* ------------------------------------------------------- the 10 s clause */
typedef struct RdDjSums {
    uint64_t joinable, joined, fewer;
    uint64_t sets, calls, offsetOnly;
    uint64_t pipeChanges, pipeDepth;
    uint64_t made, alike;
} RdDjSums;

/* a record popped (rd_perf.c rd_perf_pop) into the block's sums */
void rd__dj_add(const struct RdPerfRecord *r);
/* the block's clause at out + *at over replays (rd_perf_backend_text),
   the sums cleared; nothing without a bind in the block */
void rd__dj_block(char *out, size_t cap, size_t *at, uint32_t replays);
/* the clause's text, pure: the sums over replays, the two switches' words
   ("on", "off: ...") and whether dynamic depth state is on; the length */
size_t rd_dj_text(char *out, size_t cap, const RdDjSums *s, double replays, const char *batch,
                  const char *join, bool dynDepth);
/* rd_replay_tool --stats: one replay's record, "draw joins: ..." */
size_t rd__dj_stats_text(const struct RdPerfRecord *r, char *out, size_t cap);
/* the switch's short words for the clause: "on", "off: ICO_RD_PASS_JOIN=0",
   "off: the loss ladder", "off: the bench", "on: the tests' sabotage" */
const char *rd__dj_batch_tag(void);

/* the start's choice from the environment's words (pure: the tests'):
   batch ICO_RD_PASS_JOIN, lossRow ICO_LOSS_ROW, sabotage
   ICO_RD_PASS_JOIN_SABOTAGE (each NULL when unset); 1 on, 0 off; why the
   start line's words, *drop the sabotage */
int rd_dj_choice(const char *batch, const char *lossRow, const char *sabotage, char *why,
                 size_t cap, bool *drop);

#endif /* PORT_RENDER_RD_DRAWJOIN_H */
