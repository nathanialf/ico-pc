/* rd_beside.h: the game thread's changes to what a picture reads, made while
 * the render thread still reads it (rd_thread.h "the hand-over").
 *
 * The render thread reads the renderer's own records: the textures' texels,
 * the meshes' streams, the targets, the closed frames.  Until this file a
 * game-thread call that changed one waited for the picture's reads to end
 * (rd__texlock_own): its interpolation, its waits for the GPU and the
 * display, its uploads and its walk, 20 ms and more a picture on a slow
 * device, so the game ran at the renderer's rate.  Now the change is made
 * on a copy and put in place at the next hand-over, when the render thread
 * has read all it will:
 *
 *   a thing made      its record is filled at once, seen by the game thread
 *                     alone (RdTexRec.mine and its siblings); it goes live
 *                     later.  Until then the render thread reads its live
 *                     flag and nothing else (rd__tex_live, rd__target_live,
 *                     rd__mesh_live: asked first, by atomic loads)
 *   a thing changed   the new content is copied into the queue here; the
 *                     record takes it later
 *   a thing freed     gone for the game thread at once (RdTexRec.gone);
 *                     freed later
 *
 * Later is in the order the calls came, on the game thread, before it hands
 * over the next picture or makes any call that waited for the reads anyway
 * (rd__texlock_wait).  So a picture reads what it read before: the state as
 * the game had it at the hand-over.
 *
 * Where the reads are not open (no render thread, no picture handed over,
 * its reads ended) a change is made directly, as before.
 *
 * The memory: the copies kept are bounded by an eighth of the memory the
 * system says is available as the render thread starts (RD_BESIDE_BYTES
 * where it does not say), logged there.  A change past the bound waits for
 * the reads as before (counted in the 10 s line).  The bound is reached
 * only where the game changes that much in the time of one picture.
 *
 * ICO_RD_DECOUPLE=0 (a test's switch): nothing is kept, and every change
 * to what a picture reads waits for its reads.  Not the picture of an older
 * version's speed: at Frame rate Original those kept a mesh's rewrites
 * beside the walk (up to 256 of them, 4 MB), and here they wait too.
 *
 * The queue is the game thread's alone.  Two short locks are for both
 * threads: rd__rec_lock around the pick of a texture's or a target's slot
 * and a target's view (the replay makes both), rd__mark_lock around a
 * mesh's marks (the interpolation's scratch meshes and the joined strips
 * make them on the render thread). */
#ifndef RD_BESIDE_H
#define RD_BESIDE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the bound where the system does not say how much memory is available */
#define RD_BESIDE_BYTES (64ull << 20)

typedef void (*RdBesideFn)(void *data);

/* A change for later: size bytes of its own (8-aligned, zeroed), filled by
 * the caller now, given to fn once and then freed.  extra: bytes the caller
 * keeps for it elsewhere (counted against the bound).  go: the change is to
 * something a picture kept back reads (rd__picture_held), which is handed
 * over first; false for what no closed frame uses (a new frame's slot and
 * its temporaries).  NULL: nothing to wait for, what was kept is in place,
 * and the caller makes the change now (always so on the render thread,
 * inside a change being put in place, and under ICO_RD_DECOUPLE=0, there
 * after the wait) */
void *rd__beside(RdBesideFn fn, size_t size, size_t extra, bool go);
/* a change made now would be kept (no side effects; the answer may turn to
 * false before rd__beside is called, never to true) */
bool rd__beside_would(void);
/* the changes are kept while the reads are open (a render thread, not
 * under ICO_RD_DECOUPLE=0) */
bool rd__beside_on(void);
/* rd__texlock_wait only where they are not: for the calls whose own changes
 * all go through rd__beside */
void rd__beside_or_wait(void);
/* some are kept */
bool rd__beside_held(void);
/* every change kept put in place, in order; nothing on another thread than
 * the one that kept them or while the reads are open */
void rd__beside_apply(void);
/* this thread is putting them in place (the records freed later are seen) */
bool rd__beside_applying(void);

/* rd_set_thread_host: a host starts (the switch, the bound and the locks) */
void rd__beside_start(void);

/* the 10 s line's figures since the last take */
typedef struct RdBesideStats {
    unsigned ops, applies, full;
    uint64_t bytes, maxBytes; /* maxBytes: kept at one time */
    double ms, maxMs;         /* putting them in place */
} RdBesideStats;

void rd__beside_take(RdBesideStats *out);

/* the calling thread looks records up as the game thread does: what it made
 * and freed counts at once */
bool rd__game_side(void);

void rd__rec_lock(void);
void rd__rec_unlock(void);
void rd__mark_lock(void);
void rd__mark_unlock(void);

#endif /* RD_BESIDE_H */
