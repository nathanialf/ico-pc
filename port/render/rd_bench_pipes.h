/*
 * port/render/rd_bench_pipes.h
 *
 * The rc bench's undoings of what changed under the lamp scene between two
 * release candidates (docs/port/ANDROID_DIAGNOSTICS.md, "The bench", the
 * lamp frames' candidates; rd_bench.c RD_BENCH_S_PIPES_*, ARENA_OLD,
 * HELD_TWICE): each set by the bench with the render and submit threads
 * idle and put back the same way; nothing here runs in play.
 *
 * The pipelines made again (rd_bench_pipes.c).  While a mode is on, every
 * bind through rd__set_pipeline (rd_pipeline.c) whose pipeline is the
 * renderer's cached one for its key (rd__pipeline_cached: not a twin's,
 * not another build's) binds the mode's own pipeline for that key, made at
 * the key's first bind in the mode, on the drawing thread, from the same
 * description rd__get_pipeline makes (rd__pipeline_desc), by
 * rhi_bench_pipeline (rhi_native.h):
 *   RD_BENCH_PIPES_FRESH   every such key, compiled without the driver's
 *                          pipeline cache (what a start with no cache file
 *                          compiles: the binaries of a cold start);
 *   RD_BENCH_PIPES_CACHED  every such key, through the driver's cache (a
 *                          new pipeline object of the binary the cache
 *                          holds: the control for FRESH);
 *   RD_BENCH_PIPES_LAMPS4  only the lamps' 4-sample keys (rd__lamps_ms_keys,
 *                          the start-up set's since the native draw's live
 *                          check: before it a draw made them at first use,
 *                          on a cache that did not hold them), without the
 *                          cache.
 * Each mode's pipelines are kept while the frame is benched (a later block
 * of the mode binds the same objects, none made in a timed replay) and
 * destroyed by rd_bench_pipes_forget (the frame's free).  At most
 * RD_BENCH_PIPES_MOST a mode; a key past it binds as it was (counted).
 */
#ifndef ICO_RD_BENCH_PIPES_H
#define ICO_RD_BENCH_PIPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* rd_pipeline.c: the bind's turn (NULL outside the bench's modes: play
   binds what it always binds), and the renderer's cached pipeline for k
   with the key it is cached under (*norm; {0}: none cached) */
typedef RhiPipeline (*RdBenchPipeTurnFn)(RhiPipeline p, const RdPipeKeyInt *k);
extern RdBenchPipeTurnFn g_rdBenchPipeTurn;
RhiPipeline rd__pipeline_cached(const RdPipeKeyInt *k, RdPipeKeyInt *norm);

/* rd_mesh.c: the lamps' 4-sample keys the start-up set holds (the lamps'
   meshes on WORK2 in their 4-sample pass, rd_lamps.h LOWRESMS), added to
   out as rd__add_pipe_key adds (none unless rd__lamps_lowres_ms) */
uint32_t rd__lamps_ms_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

enum { RD_BENCH_PIPES_FRESH = 1, RD_BENCH_PIPES_CACHED, RD_BENCH_PIPES_LAMPS4, RD_BENCH_PIPES_N };

#define RD_BENCH_PIPES_MOST 128

typedef struct RdBenchPipesCounts {
    uint32_t made;        /* pipelines made again */
    uint32_t viaCache;    /* of them through the driver's cache */
    uint32_t noCache;     /* of them without it */
    uint32_t failed;      /* asked for and not made (the bind kept its own) */
    uint32_t overBound;   /* keys past RD_BENCH_PIPES_MOST (bound as they were) */
    uint64_t binds;       /* binds seen in the mode */
    uint64_t turned;      /* of them bound to a pipeline made again */
    uint64_t notCached;   /* bound as they were: not the cache's pipeline for the key */
    uint64_t outside;     /* bound as they were: outside the mode's keys (LAMPS4) */
    double ms, longestMs; /* the creations' time on the drawing thread */
    uint32_t lampsKeys;   /* LAMPS4: the lamps' 4-sample keys looked for */
} RdBenchPipesCounts;

/* the mode on (the threads idle; another mode's turn replaced), off (the
   pipelines made kept), every mode's pipelines destroyed (the GPU idle or
   not: the RHI's destroy waits for the frames in flight) */
void rd_bench_pipes_on(int mode);
void rd_bench_pipes_off(void);
void rd_bench_pipes_forget(void);
/* the mode's counts since its pipelines were last forgotten */
void rd_bench_pipes_counts(int mode, RdBenchPipesCounts *out);

/* rd_mesh.c: the rc bench's mesh places (RD_BENCH_S_ARENA_OLD), each call
 * with the GPU idle (the caller's rhi_wait_idle: no picture reads a span
 * these free or write):
 *   rd__mesh_gpu_place_of       m's spans now (chunk 0: none in the arena)
 *   rd__mesh_gpu_free_retired_now  every retired span free at once (the
 *                               old arena's: a span let go was free again
 *                               at once); the count and *bytes
 *   rd__mesh_gpu_drop_now       m's spans free at once and none held: the
 *                               next upload reserves it by first fit, as
 *                               the old arena placed a mesh made then
 *   rd__mesh_gpu_place_at       m's spans free at once and exactly at's
 *                               taken (false: one is not free; m then holds
 *                               none, the next upload reserves it), m dirty:
 *                               the next upload writes it there in place
 *                               (rd_arena_guard.h rd__arena_bench_once) */
typedef struct RdMeshPlace {
    uint8_t chunk;
    uint64_t off, streamSpan, indexOff, indexSpan;
} RdMeshPlace;

void rd__mesh_gpu_place_of(const RdMeshRec *m, RdMeshPlace *out);
uint32_t rd__mesh_gpu_free_retired_now(uint64_t *bytes);
void rd__mesh_gpu_drop_now(RdMeshRec *m);
bool rd__mesh_gpu_place_at(RdMeshRec *m, const RdMeshPlace *at);

/* rd_bench_undo.c, for rd_bench.c's switches (rd_bench.h RD_BENCH_S_*):
 * the frame benched now (rd_bench_apply), an undoing set (switchSet) and
 * put back (rd_bench_switches_restore), everything they made let go
 * (rd_bench_frame_free), and the bytes HELD_TWICE holds once more (0: not
 * offered) */
struct RdFrame;
void rd__bench_undo_frame(struct RdFrame *f);
void rd__bench_undo_set(int sw);
void rd__bench_undo_unset(int sw);
void rd__bench_undo_forget(void);
size_t rd__bench_held_bytes_now(void);

#ifdef __cplusplus
}
#endif

#endif /* ICO_RD_BENCH_PIPES_H */
