/* rd_arena_guard.h: no write into a mesh range an unfinished picture may
 * still read (docs/port/NATIVE_DRAW.md, "The arena's rewrites").
 *
 * The device arena (rd_internal.h, rd_mesh.c) holds each drawn VU mesh's
 * stream, mark bytes and lists.  A mesh rewritten on the CPU
 * (rd_update_vu_mesh: the morphs, which mark it gpuDirty whether or not a
 * byte changed; the joined and winding marks, the shared list made after
 * its first upload) is uploaded again at the next replay's start, before
 * its first pass.  That copy used to write the range the pictures before
 * had drawn from.  It is correct by the specification: the copy's barrier
 * names the vertex stage on its first side (rhi/vk/vk_cmd.c
 * vkr_buf_earlier_stages).  A driver that ran an earlier picture's vertex
 * work after a copy it took for independent would still draw a few of that
 * picture's triangles from the next picture's vertices.  On the reference
 * path a picture reads the stream once, in the VU pre-pass at its start (its
 * draws read the pre-pass's record and the lists); the native draw reads it
 * in every pass's vertex shaders, up to the picture's last pass.
 *
 * Now (rd_upload.c rd__upload_meshes, rd_mesh.c rd__mesh_gpu_restream):
 *   - a rewrite takes a fresh span of the mesh's chunk for the stream and
 *     its marks; the lists stay where they are unless they changed
 *     (gpuIndexDirty: the shared list made after the first upload; or a new
 *     size), and then the mesh takes a fresh block for both;
 *   - the old span is retired, not freed: rd__mesh_gpu_reclaim frees it at
 *     the first upload of a replay RHI_FRAMES_IN_FLIGHT replays after the one
 *     it was retired in.  Each replay begins with one rd__wait_frame
 *     (rd_replay.c), which waits for its frame slot's earlier use, so when
 *     replay R + RHI_FRAMES_IN_FLIGHT records, replay R is finished on the
 *     GPU as the CPU saw it through a fence.  A mesh freed between replays
 *     (meshFree, a regrown block) is retired the same way, tagged with the
 *     newest replay begun;
 *   - so a range is written only when every picture that could draw from it
 *     is finished: no barrier's order between two pictures is relied on;
 *   - no room for a fresh span (its chunk and every other full, no new chunk
 *     made): the mesh is drawn from the upload ring in that replay (its frame
 *     slot's, recycled only with the slot; rd_replay_vu.c vuSource takes the
 *     ring while gpuDirty), never from a range being written; counted, and
 *     the next replay tries again.
 * Cost: a mesh rewritten every replay holds at most RHI_FRAMES_IN_FLIGHT + 1
 * stream spans at once (its own and those retired in the last two replays);
 * the lists are copied again only when they changed, where every rewrite
 * copied them before.  The copies a replay are as many as before.
 *
 * The counts (rd__arena_text, on the native draw's line; the in-place count
 * on the gap in numbers, rd_overlap.h): the rewrites, those into a fresh
 * span (and those with the lists), their bytes, the meshes drawn from the
 * ring for want of room, the retired bytes not yet free at most, and the
 * rewrites written in place over a range a replay not yet past its frame
 * slot's fence drew from (0 by construction; the tests' word below makes
 * them).
 *
 * The tests' word ICO_RD_ARENA_IN_PLACE=1 (read once) writes a rewrite in
 * place again, the old way, so a test sees the count it holds to 0 counted.
 * rd__arena_late_read (tests only, no word) draws each mesh rewritten in
 * the current replay from the spans it had before the rewrite: the picture
 * before's draws as a driver would run them after this replay's copies (the
 * fault model, rd_arena_guard_test).  rd__arena_trace records every range a
 * replay drew from and wrote, for the test's own overlap check. */
#ifndef RD_ARENA_GUARD_H
#define RD_ARENA_GUARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h"

struct RdMeshRec;

typedef struct RdArenaCounts {
    uint64_t rewrites;                /* uploads of a mesh the arena already held */
    uint64_t fresh;                   /* of them into a fresh stream span */
    uint64_t freshLists;              /* of those with the lists into a fresh block too */
    uint64_t bytes;                   /* the rewrites' bytes copied */
    uint64_t inPlace;                 /* written in place (ICO_RD_ARENA_IN_PLACE) */
    uint64_t inPlaceOver;             /* of them over a range a replay not past its fence drew */
    uint64_t inPlaceBytes;            /* their bytes */
    uint64_t ring;                    /* meshes drawn from the ring for want of a fresh span */
    uint64_t retiredNow, retiredPeak; /* bytes retired and not yet free */
    uint64_t lost;        /* bytes of spans with no memory for their retirement (never reused) */
    uint64_t lateReads;   /* the tests' late read: draws it moved */
    uint64_t benchPlaced; /* the rc bench's re-placements written (not rewrites) */
} RdArenaCounts;

/* the tests' ICO_RD_ARENA_IN_PLACE=1 (read once), or the rc bench's: true
   where rd__upload_meshes writes a mesh again in place (called once at its
   start) */
bool rd__arena_in_place(void);
/* The rc bench (rd_bench_pipes.h, RD_BENCH_S_ARENA_OLD): in place on (1)
 * for its blocks, the old write, or off again (0); and once: the next
 * upload writes the meshes the bench placed again (rd__mesh_gpu_place_at,
 * the GPU idle) where they now lie, counted as benchPlaced, not as
 * rewrites (no picture reads them: none in flight) */
void rd__arena_bench_in_place(int on);
void rd__arena_bench_once(void);
/* rd_upload.c: m written again into the arena (inPlace, or into a fresh
   span; lists: its lists too), bytes copied; counts it, its in-place
   verdict against the replays not past their fence, the gap in numbers'
   in-place count and the live check's rewrites of this replay */
void rd__arena_rewrite(const struct RdMeshRec *m, bool inPlace, bool lists, uint64_t bytes);
/* rd_upload.c rd__upload_meshes' start: the replay's rewrites begun (none
   yet: rd__arena_rewrites_of finds it with 0) */
void rd__arena_replay(void);
/* rd_upload.c: m drawn from the ring in this replay (no room for a fresh span) */
void rd__arena_ring(void);
/* rd_mesh.c: the bytes retired now; a span lost */
void rd__arena_retired(uint64_t nowBytes);
void rd__arena_lost(uint64_t bytes);
/* rd_upload.c: a copy into the arena (chunk 1 based), for the trace */
void rd__arena_write(uint8_t chunk, uint64_t off, uint64_t size);
/* rd_replay_vu.c vuSource: m drawn from its device copy in this replay
   (noted once a replay; the trace); under the late read a mesh rewritten
   in this replay is drawn from its spans before the rewrite (*buf, *bufSize,
   *streamOff, *indexOff, *streamSize changed) */
void rd__arena_read(struct RdMeshRec *m, RhiBuffer *buf, uint64_t *bufSize, uint64_t *streamOff,
                    uint64_t *indexOff, uint64_t *streamSize);

void rd__arena_counts(RdArenaCounts *out);
/* the counts and the trace emptied (tests) */
void rd__arena_reset(void);
/* "the arena's rewrites: 120 meshes written again, 120 into a fresh range
   (0 with their lists, 6866 KB), 0 in place over a range a picture not yet
   past its frame slot's fence drew (0 in place in all); spans retired and
   not yet free at most 172 KB; 0 meshes drawn from the upload ring for want
   of a fresh range"; the length written, as snprintf */
int rd__arena_text(char *out, size_t cap);
/* tests: the late read on or off */
void rd__arena_late_read(bool on);

typedef struct RdArenaRange {
    uint32_t replay; /* g_rd.replayCounter */
    uint8_t chunk;   /* 1 based */
    uint8_t write;   /* 1 a copy into the arena, 0 a draw's read */
    uint64_t off, size;
} RdArenaRange;

/* tests: on empties the trace and records every range read and written */
void rd__arena_trace(bool on);
const RdArenaRange *rd__arena_trace_get(size_t *n);

/* The meshes a replay wrote again (the live check, rd_live_pic.h: a
 * picture's next replay's rewrites, while it may have been unfinished):
 * their count, those in place, their bytes and the first RD_ARENA_NAMED
 * names (RdMeshRec.name) with their in-place flag. */
#define RD_ARENA_NAMED 16
#define RD_ARENA_NAME 24

typedef struct RdArenaRewrites {
    uint32_t replay; /* RdPerfRecord.replay (g_rdPerf.replay) */
    uint32_t meshes, inPlace;
    uint64_t bytes;
    uint32_t named;
    char name[RD_ARENA_NAMED][RD_ARENA_NAME];
    uint8_t namedInPlace[RD_ARENA_NAMED];
} RdArenaRewrites;

/* the rewrites of replay (RdPerfRecord.replay) while it is among the last
   few; false: not kept (out zeroed, its replay set) */
bool rd__arena_rewrites_of(uint32_t replay, RdArenaRewrites *out);
/* whether r names a mesh called name ("" never) */
bool rd__arena_rewrites_name(const RdArenaRewrites *r, const char *name, bool *inPlace);

#endif /* RD_ARENA_GUARD_H */
