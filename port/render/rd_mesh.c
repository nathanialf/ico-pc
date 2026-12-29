/* rd_mesh.c: rd_mesh.h's recording half.
 *
 *   the mesh registry   rd_create_vu_mesh builds a mesh once from the VIF
 *                       UNPACK payloads Packet.c packed: the vertex stream
 *                       without the batches' GIF tags and the static index
 *                       list (ICO_VU_INDEX(kick, corner), the strip rule
 *                       vu1ref_static_kicks encodes).  Replay uploads both
 *                       into the frame's ring once per replayed frame.
 *   the VU image        one per list, at record time: VU1 data memory and
 *                       the VF registers the SET_* routines load (a Vu1Ref,
 *                       vu1_ref.h), the resident program and the last BEGIN
 *                       code (rd_mesh.h, "VU1 state per list").
 *   the draws           rd_draw_vu_mesh / rd_draw_vu_grid / rd_draw_vu_particles
 *                       record RDC_MESH / RDC_SKINNED / RDC_GRID /
 *                       RDC_PARTICLES with the RdVuPayload layout of
 *                       rd_mesh.h; rd_replay.c draws them.
 *   the pipelines       the (program, code) table and the VU families of
 *                       the reachable pipeline set.
 *
 * The particle end-tag quirk: a particle batch
 * that stores no sprite writes its EOP tag through an earlier program's vi04,
 * which after a normal or mesh loop is VU memory 0, and the cluster region
 * test then rejects every skinned triangle of the list until the next common
 * block.  Not reproduced (the shaders take mem[0..1] from the list image,
 * which keeps the common block): it would make skinned characters vanish for
 * the rest of a list on the PS2 behind any fully culled particle batch drawn
 * before them in the same list, an effect no stage is known to rely on.
 * rd_draw_vu_particles runs the CPU reference on a copy of the list image to
 * see whether a batch would have clobbered the common block, and a skinned
 * draw later in that list then logs once. */
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/region.h" /* ico_region: which disc's VU programs */
#include "rd_glow_source.h"
#include "rd_internal.h"
#include "rd_arena_guard.h" /* the retired spans' counts and the tests' in-place word */
#include "rd_beside.h"      /* the changes made beside a picture's reads */
#include "rd_bench_pipes.h" /* the lamps' 4-sample keys; the rc bench's mesh places */
#include "rd_hold.h"
#include "rd_lamps.h"       /* rd__lamps_lowres_ms: the lamps' 4-sample pass */
#include "rd_ledger_live.h" /* the scene ledger: meshes built, draws, draws left out */
#include "rd_fastps.h"      /* RD_NODUAL_FAST: the native keys clear it */
#include "rd_native.h"      /* the native draw's keys in the start-up set */
#include "rd_nodiscard.h"   /* RD_NODUAL_NODISCARD */
#include "rd_mesh.h"
#include "rd_occ_pay.h"      /* rd__occ_pay_forget: a save state loaded */
#include "rd_pp_judge_run.h" /* the pre-pass timed in play: the second set */
#include "rd_zc_judge.h"     /* rd__zcj_jump */
#include "rd_vu_rec_early.h"
#include "rd_vu_share.h"
#include "shader_consts.h"
#include "vu1_ref.h"
#include "xxh3.h"

/* ------------------------------------------------------------- registry */

RdMeshRec *rd__mesh_rec(uint32_t id)
{
    uint32_t slot = (id & 0xFFFF) - 1;
    if (id == 0 || slot >= RD_MESH_SLOTS || !g_rd.meshes) {
        return NULL;
    }
    RdMeshRec *m = &g_rd.meshes[slot];
    if (slot < RD_MAX_MESHES && rd__game_side() && (m->mine || m->gone)) {
        /* made or freed beside a picture's reads (rd_beside.h) */
        return m->gen == (id >> 16) && (!m->gone || rd__beside_applying()) ? m : NULL;
    }
    return rd__mesh_live(m) && m->gen == (id >> 16) ? m : NULL;
}

/* ---------------------------------------------------- the device arena */

typedef struct ArenaSpan {
    uint64_t off, size;
} ArenaSpan;

typedef struct ArenaChunk {
    RhiBuffer buf;
    uint64_t size;
    ArenaSpan *free; /* sorted by offset, never adjacent */
    uint32_t freeCount, freeCap;
} ArenaChunk;

static ArenaChunk s_arena[RD_MESH_CHUNKS];

static bool spanInsert(ArenaChunk *c, uint32_t at, uint64_t off, uint64_t size)
{
    if (c->freeCount == c->freeCap) {
        const uint32_t cap = c->freeCap ? c->freeCap * 2 : 64;
        ArenaSpan *p = realloc(c->free, cap * sizeof(*p));
        if (!p) {
            return false;
        }
        c->free = p;
        c->freeCap = cap;
    }
    memmove(&c->free[at + 1], &c->free[at], (c->freeCount - at) * sizeof(ArenaSpan));
    c->free[at].off = off;
    c->free[at].size = size;
    c->freeCount++;
    return true;
}

static void spanRemove(ArenaChunk *c, uint32_t at)
{
    memmove(&c->free[at], &c->free[at + 1], (c->freeCount - at - 1) * sizeof(ArenaSpan));
    c->freeCount--;
}

/* first fit in c of size bytes at an offset aligned to align */
static bool chunkAlloc(ArenaChunk *c, uint64_t size, uint64_t align, uint64_t *out)
{
    for (uint32_t i = 0; i < c->freeCount; i++) {
        ArenaSpan *f = &c->free[i];
        const uint64_t a = (f->off + align - 1) / align * align;
        if (a + size > f->off + f->size) {
            continue;
        }
        const uint64_t head = a - f->off, tail = f->off + f->size - (a + size);
        if (head == 0 && tail == 0) {
            spanRemove(c, i);
        } else if (head == 0) {
            f->off = a + size;
            f->size = tail;
        } else {
            f->size = head;
            if (tail && !spanInsert(c, i + 1, a + size, tail)) {
                f->size = head + size + tail; /* undone: no memory for the span */
                return false;
            }
        }
        *out = a;
        return true;
    }
    return false;
}

static void chunkFree(ArenaChunk *c, uint64_t off, uint64_t size)
{
    uint32_t i = 0;
    while (i < c->freeCount && c->free[i].off < off) {
        i++;
    }
    const bool joinPrev = i > 0 && c->free[i - 1].off + c->free[i - 1].size == off;
    const bool joinNext = i < c->freeCount && off + size == c->free[i].off;
    if (joinPrev && joinNext) {
        c->free[i - 1].size += size + c->free[i].size;
        spanRemove(c, i);
    } else if (joinPrev) {
        c->free[i - 1].size += size;
    } else if (joinNext) {
        c->free[i].off = off;
        c->free[i].size += size;
    } else {
        spanInsert(c, i, off, size); /* lost on no memory: a leak of arena space only */
    }
}

/* ------------------------------------------------ the retired spans
 *
 * A span a mesh lets go is retired with the newest replay begun
 * (g_rd.replayCounter: the newest that may have drawn from it) and freed by
 * rd__mesh_gpu_reclaim once RHI_FRAMES_IN_FLIGHT more replays have begun:
 * each replay's rd__wait_frame (rd_replay.c) waited for its frame slot, so
 * when replay R + RHI_FRAMES_IN_FLIGHT records, replay R is finished on the
 * GPU, and a write recorded then cannot meet any of its reads
 * (rd_arena_guard.h). */
typedef struct ArenaRetired {
    uint64_t off, size;
    uint32_t replay;
    uint8_t chunk;
} ArenaRetired;

static ArenaRetired *s_retired;
static uint32_t s_retiredN, s_retiredCap;
static uint64_t s_retiredBytes;

static void spanRetire(uint8_t chunk, uint64_t off, uint64_t size)
{
    if (chunk == 0 || chunk > RD_MESH_CHUNKS || size == 0 || !s_arena[chunk - 1].buf.id) {
        return;
    }
    if (s_retiredN == s_retiredCap) {
        /* those whose readers are past their fence first (a stage's meshes
           freed at once), then more room */
        rd__mesh_gpu_reclaim();
    }
    if (s_retiredN == s_retiredCap) {
        const uint32_t cap = s_retiredCap ? s_retiredCap * 2u : 1024u;
        ArenaRetired *p = realloc(s_retired, (size_t)cap * sizeof(*p));
        if (!p) {
            rd__arena_lost(size); /* never freed: arena space lost, never a range reused early */
            return;
        }
        s_retired = p;
        s_retiredCap = cap;
    }
    s_retired[s_retiredN].off = off;
    s_retired[s_retiredN].size = size;
    s_retired[s_retiredN].replay = g_rd.replayCounter;
    s_retired[s_retiredN].chunk = chunk;
    s_retiredN++;
    s_retiredBytes += size;
    rd__arena_retired(s_retiredBytes);
}

void rd__mesh_gpu_reclaim(void)
{
    uint32_t k = 0;
    for (uint32_t i = 0; i < s_retiredN; i++) {
        const uint8_t c = s_retired[i].chunk;
        if (s_retired[i].replay + RHI_FRAMES_IN_FLIGHT <= g_rd.replayCounter) {
            if (s_arena[c - 1].buf.id) {
                chunkFree(&s_arena[c - 1], s_retired[i].off, s_retired[i].size);
            }
            s_retiredBytes -= s_retired[i].size;
        } else {
            s_retired[k++] = s_retired[i];
        }
    }
    s_retiredN = k;
    rd__arena_retired(s_retiredBytes);
}

/* the stream's span and the lists' span retired (one span where they still
   lie as made, the lists right after the stream) */
static void meshGpuRelease(RdMeshRec *m)
{
    if (m->gpuChunk && m->gpuChunk <= RD_MESH_CHUNKS && s_arena[m->gpuChunk - 1].buf.id) {
        if (m->gpuIndexOff == m->gpuOff + m->gpuStreamSpan) {
            spanRetire(m->gpuChunk, m->gpuOff, m->gpuStreamSpan + m->gpuIndexSpan);
        } else {
            spanRetire(m->gpuChunk, m->gpuOff, m->gpuStreamSpan);
            spanRetire(m->gpuChunk, m->gpuIndexOff, m->gpuIndexSpan);
        }
    }
    m->gpuChunk = 0;
    m->gpuOff = m->gpuIndexOff = m->gpuStreamSpan = m->gpuIndexSpan = m->gpuIndexBytes = 0;
    m->gpuIndexDirty = 0;
}

/* a fresh block of sNeed + iNeed bytes at align in any chunk (existing
   chunks first, then a new one): its chunk (1 based) and offset; false
   when the arena has no room */
static bool takeBlock(uint64_t sNeed, uint64_t iNeed, uint64_t align, uint8_t *chunk, uint64_t *at)
{
    const uint64_t need = sNeed + iNeed;
    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t i = 0; i < RD_MESH_CHUNKS; i++) {
            ArenaChunk *c = &s_arena[i];
            if (!c->buf.id) {
                if (pass == 0) {
                    continue; /* existing chunks first */
                }
                const uint64_t size = need > RD_MESH_CHUNK ? need : RD_MESH_CHUNK;
                c->buf = rhi_create_buffer(
                    &(RhiBufferDesc){size, RHI_BUF_INDEX | RHI_BUF_STORAGE_READ | RHI_BUF_COPY_DST,
                                     RHI_MEM_DEVICE, "rd mesh arena"});
                if (!c->buf.id) {
                    return false;
                }
                c->size = size;
                c->freeCount = 0;
                if (!spanInsert(c, 0, 0, size)) {
                    return false;
                }
            }
            uint64_t off;
            if (chunkAlloc(c, need, align, &off)) {
                *chunk = (uint8_t)(i + 1);
                *at = off;
                return true;
            }
        }
    }
    return false;
}

static void arenaFull(void)
{
    rd__log_once(RD_ONCE_MESH_ARENA,
                 "mesh arena full (%u chunks): meshes past it are drawn from "
                 "the upload ring",
                 RD_MESH_CHUNKS);
}

bool rd__mesh_gpu_reserve(RdMeshRec *m, uint64_t streamBytes, uint64_t indexBytes, uint64_t align)
{
    if (!g_rd.hasDevice) {
        return false;
    }
    const uint64_t indexAt = (streamBytes + 15) / 16 * 16;
    const uint64_t iNeed = indexBytes ? indexBytes : 4;
    if (m->gpuChunk && m->gpuStreamSpan >= streamBytes && m->gpuIndexSpan >= iNeed) {
        return true; /* the spans it has (the tests' in-place write) */
    }
    meshGpuRelease(m);
    uint8_t chunk = 0;
    uint64_t off = 0;
    if (!takeBlock(indexAt, iNeed, align, &chunk, &off)) {
        arenaFull();
        return false;
    }
    m->gpuChunk = chunk;
    m->gpuOff = off;
    m->gpuStreamSpan = indexAt;
    m->gpuIndexOff = off + indexAt;
    m->gpuIndexSpan = iNeed;
    return true;
}

bool rd__mesh_gpu_restream(RdMeshRec *m, uint64_t streamBytes, uint64_t indexBytes, uint64_t align,
                           bool indexChanged, bool *indexMoved)
{
    *indexMoved = false;
    if (!g_rd.hasDevice || m->gpuChunk == 0 || m->gpuChunk > RD_MESH_CHUNKS ||
        !s_arena[m->gpuChunk - 1].buf.id) {
        return false;
    }
    const uint64_t sNeed = streamBytes ? (streamBytes + 15) / 16 * 16 : 16;
    const uint64_t iNeed = indexBytes ? indexBytes : 4;
    const uint8_t chunk0 = m->gpuChunk;
    const uint64_t off0 = m->gpuOff, span0 = m->gpuStreamSpan;
    uint64_t off = 0;
    if (!indexChanged && m->gpuIndexSpan >= iNeed &&
        chunkAlloc(&s_arena[chunk0 - 1], sNeed, align, &off)) {
        /* the stream alone: the lists stay (the same buffer: the keep
           stage reads them through the stream's group, rd_replay_vu.c
           cmpSource) */
        spanRetire(chunk0, off0, span0); /* (of a block as made: its head, the lists kept) */
        m->gpuOff = off;
        m->gpuStreamSpan = sNeed;
        return true;
    }
    uint8_t chunk = 0;
    if (!takeBlock(sNeed, iNeed, align, &chunk, &off)) {
        arenaFull();
        return false;
    }
    meshGpuRelease(m); /* both old spans retired */
    m->gpuChunk = chunk;
    m->gpuOff = off;
    m->gpuStreamSpan = sNeed;
    m->gpuIndexOff = off + sNeed;
    m->gpuIndexSpan = iNeed;
    *indexMoved = true;
    return true;
}

/* ------------------------------------- the rc bench's places (rd_bench_pipes.h)
 * Each with the GPU idle (the bench's rhi_wait_idle), so a span freed at
 * once here has no reader left: what the old arena did with every span. */

/* exactly [off, off + size) of c taken, where it lies inside one free span */
static bool chunkTake(ArenaChunk *c, uint64_t off, uint64_t size)
{
    for (uint32_t i = 0; i < c->freeCount; i++) {
        ArenaSpan *f = &c->free[i];
        if (f->off > off || off + size > f->off + f->size) {
            continue;
        }
        const uint64_t head = off - f->off, tail = f->off + f->size - (off + size);
        if (head == 0 && tail == 0) {
            spanRemove(c, i);
        } else if (head == 0) {
            f->off = off + size;
            f->size = tail;
        } else {
            f->size = head;
            if (tail && !spanInsert(c, i + 1, off + size, tail)) {
                f->size = head + size + tail; /* undone: no memory for the span */
                return false;
            }
        }
        return true;
    }
    return false;
}

void rd__mesh_gpu_place_of(const RdMeshRec *m, RdMeshPlace *out)
{
    memset(out, 0, sizeof(*out));
    if (m == NULL || m->gpuChunk == 0 || m->gpuChunk > RD_MESH_CHUNKS) {
        return;
    }
    out->chunk = m->gpuChunk;
    out->off = m->gpuOff;
    out->streamSpan = m->gpuStreamSpan;
    out->indexOff = m->gpuIndexOff;
    out->indexSpan = m->gpuIndexSpan;
}

uint32_t rd__mesh_gpu_free_retired_now(uint64_t *bytes)
{
    const uint32_t n = s_retiredN;
    *bytes = s_retiredBytes;
    for (uint32_t i = 0; i < s_retiredN; i++) {
        const uint8_t c = s_retired[i].chunk;
        if (c >= 1 && c <= RD_MESH_CHUNKS && s_arena[c - 1].buf.id) {
            chunkFree(&s_arena[c - 1], s_retired[i].off, s_retired[i].size);
        }
    }
    s_retiredN = 0;
    s_retiredBytes = 0;
    rd__arena_retired(0);
    return n;
}

/* m's spans back to their chunk's free list at once (meshGpuRelease's two
   cases), none held */
static void spansFreeNow(RdMeshRec *m)
{
    if (m->gpuChunk && m->gpuChunk <= RD_MESH_CHUNKS && s_arena[m->gpuChunk - 1].buf.id) {
        ArenaChunk *c = &s_arena[m->gpuChunk - 1];
        if (m->gpuIndexOff == m->gpuOff + m->gpuStreamSpan) {
            chunkFree(c, m->gpuOff, m->gpuStreamSpan + m->gpuIndexSpan);
        } else {
            chunkFree(c, m->gpuOff, m->gpuStreamSpan);
            chunkFree(c, m->gpuIndexOff, m->gpuIndexSpan);
        }
    }
    m->gpuChunk = 0;
    m->gpuOff = m->gpuIndexOff = m->gpuStreamSpan = m->gpuIndexSpan = m->gpuIndexBytes = 0;
    m->gpuIndexDirty = 0;
}

void rd__mesh_gpu_drop_now(RdMeshRec *m)
{
    if (m != NULL) {
        spansFreeNow(m);
        m->gpuDirty = 1;
        m->replaySeen = 0;
    }
}

bool rd__mesh_gpu_place_at(RdMeshRec *m, const RdMeshPlace *at)
{
    if (m == NULL) {
        return false;
    }
    spansFreeNow(m);
    m->gpuDirty = 1;
    m->replaySeen = 0;
    if (at->chunk == 0 || at->chunk > RD_MESH_CHUNKS || !s_arena[at->chunk - 1].buf.id) {
        return false;
    }
    ArenaChunk *c = &s_arena[at->chunk - 1];
    const bool one = at->indexOff == at->off + at->streamSpan;
    if (one ? !chunkTake(c, at->off, at->streamSpan + at->indexSpan)
            : !chunkTake(c, at->off, at->streamSpan)) {
        return false;
    }
    if (!one && !chunkTake(c, at->indexOff, at->indexSpan)) {
        chunkFree(c, at->off, at->streamSpan);
        return false;
    }
    m->gpuChunk = at->chunk;
    m->gpuOff = at->off;
    m->gpuStreamSpan = at->streamSpan;
    m->gpuIndexOff = at->indexOff;
    m->gpuIndexSpan = at->indexSpan;
    m->gpuIndexDirty = 1;
    return true;
}

RhiBuffer rd__mesh_gpu_buffer(uint32_t chunk)
{
    return chunk && chunk <= RD_MESH_CHUNKS ? s_arena[chunk - 1].buf : (RhiBuffer){0};
}

/* rd_vu_rec_early.h: the first chunk made at start-up, as the first mesh's
   reserve above would make it (a mesh larger than RD_MESH_CHUNK then gets
   a chunk of its own after it) */
bool rd__mesh_arena_ready(void)
{
    return s_arena[0].buf.id != 0;
}

uint64_t rd__mesh_arena_chunk_bytes(void)
{
    return RD_MESH_CHUNK;
}

bool rd__mesh_arena_prepare(void)
{
    ArenaChunk *c = &s_arena[0];
    if (!g_rd.hasDevice) {
        return false;
    }
    if (c->buf.id) {
        return true;
    }
    c->buf = rhi_create_buffer(
        &(RhiBufferDesc){RD_MESH_CHUNK, RHI_BUF_INDEX | RHI_BUF_STORAGE_READ | RHI_BUF_COPY_DST,
                         RHI_MEM_DEVICE, "rd mesh arena"});
    if (!c->buf.id) {
        return false;
    }
    c->size = RD_MESH_CHUNK;
    c->freeCount = 0;
    if (!spanInsert(c, 0, 0, RD_MESH_CHUNK)) {
        rhi_destroy_buffer(c->buf);
        c->buf = (RhiBuffer){0};
        c->size = 0;
        return false;
    }
    return true;
}

uint64_t rd__mesh_gpu_buffer_size(uint32_t chunk)
{
    return chunk && chunk <= RD_MESH_CHUNKS ? s_arena[chunk - 1].size : 0;
}

void rd__mesh_gpu_shutdown(void)
{
    for (uint32_t i = 0; i < RD_MESH_CHUNKS; i++) {
        if (s_arena[i].buf.id && g_rd.hasDevice) {
            rhi_destroy_buffer(s_arena[i].buf);
        }
        free(s_arena[i].free);
    }
    memset(s_arena, 0, sizeof(s_arena));
    free(s_retired); /* the buffers are gone: nothing left to free */
    s_retired = NULL;
    s_retiredN = s_retiredCap = 0;
    s_retiredBytes = 0;
    if (g_rd.meshes) {
        for (uint32_t i = 0; i < RD_MESH_SLOTS; i++) {
            RdMeshRec *m = &g_rd.meshes[i];
            m->gpuChunk = 0;
            m->gpuOff = m->gpuIndexOff = m->gpuStreamSpan = m->gpuIndexSpan = 0;
            m->gpuIndexBytes = 0;
            m->gpuIndexDirty = 0;
        }
    }
}

/* meshes rd_vu_mesh_retire marked stale and not yet freed */
static uint32_t s_staleCount;

static void meshLiveSet(RdMeshRec *m, uint8_t live)
{
    __atomic_store_n(&m->live, live, __ATOMIC_RELAXED);
}

static void meshFree(RdMeshRec *m)
{
    if (m->stale && s_staleCount) {
        s_staleCount--;
    }
    m->stale = 0;
    rd__hold_mesh_written(); /* a stream gone (rd_hold.h) */
    meshGpuRelease(m);       /* its span of the device arena */
    for (int i = 0; i < 2; i++) {
        free(m->hist[i].stream);
        m->hist[i].stream = NULL;
    }
    free(m->stream);
    free(m->index);
    rd__vu_share_free(m); /* its shared list (rd_vu_share.h) */
    free(m->kickMark);
    free(m->batches);
    free(m->cardStrips);
    m->cardStrips = NULL;
    m->cardStripCount = 0;
    m->stream = NULL;
    m->index = NULL;
    m->kickMark = NULL;
    m->markCount = 0;
    m->facingFrom = RD_MESH_FACING_NONE;
    m->batches = NULL;
    meshLiveSet(m, 0);
    m->mine = m->gone = 0;
    m->next = NULL; /* its owner, a rewrite kept, has ended before a free kept after it */
    m->vu = 0;
}

/* Frees VU meshes no frame has drawn for a while when the registry runs
 * full: the seki side keeps the packets and builds a mesh again on its next
 * draw (rd_vu_mesh_valid).  Meshes drawn in the open frame or the two
 * retained ones are kept. */
static void evict(void)
{
    uint32_t freed = 0;
    for (uint32_t age = 600; age >= 3 && freed == 0; age /= 2) {
        for (uint32_t i = 0; i < RD_MAX_MESHES; i++) {
            RdMeshRec *m = &g_rd.meshes[i];
            if (m->live && m->vu && m->lastUsed + age < g_rd.frameCounter) {
                meshFree(m);
                freed++;
            }
        }
    }
    rd__log_once(RD_ONCE_VU_MESHES, "mesh registry full: %u meshes not drawn lately evicted",
                 freed);
}

/* the highest generation a mesh of an earlier rd_init had (rd__mesh_shutdown):
 * a slot used for the first time after rd_init starts above it, so an id
 * the game kept from before (a packet's mesh, Packet.c pac_HostMeshFor)
 * names no mesh of this renderer and is built again (rd_vu_mesh_valid) */
static uint32_t s_genFloor;
/* The slots live at rd_drop_vu_meshes: the next generation of each goes
 * above the floor once, when it is next taken (a free slot's is raised at
 * the drop itself).  The floor applies once per slot, so a slot keeps the
 * full 16-bit cycle after a wrap (review finding 3: a floor applied at
 * every allocation shrank a wrapped slot's cycle to 0xFFFF - floor values,
 * and a stale packet id could name a new mesh). */
static uint8_t s_floorPending[RD_MESH_SLOTS / 8];

/* A free slot's record, emptied, the calling thread's until meshLive: one of
 * the game's (the game thread), or with scratch one of the interpolation's
 * (the thread that interpolates) */
static RdMeshRec *meshAlloc(uint32_t *id, bool scratch)
{
    if (!g_rd.meshes) {
        return NULL;
    }
    const uint32_t from = scratch ? RD_MAX_MESHES : 0, to = scratch ? RD_MESH_SLOTS : RD_MAX_MESHES;
    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t i = from; i < to; i++) {
            RdMeshRec *m = &g_rd.meshes[i];
            if (m->live || m->mine) {
                continue;
            }
            /* a slot first used since rd_init starts above the floor */
            uint32_t base = m->gen ? m->gen : s_genFloor;
            if (s_floorPending[i >> 3] & (1u << (i & 7))) {
                s_floorPending[i >> 3] &= (uint8_t)~(1u << (i & 7));
                base = base > s_genFloor ? base : s_genFloor;
            }
            uint32_t gen = (base + 1) & 0xFFFF;
            /* all but live, 0 already: a picture's walk may ask for it by an
               older id of the slot (rd__mesh_live) */
            memset((char *)m + offsetof(RdMeshRec, vu), 0, sizeof(*m) - offsetof(RdMeshRec, vu));
            m->gen = gen ? gen : 1;
            m->mine = 1;
            m->lastUsed = scratch ? 0 : g_rd.frameCounter;
            *id = (m->gen << 16) | (i + 1);
            rd__hold_mesh_written(); /* a stream made (rd_hold.h) */
            return m;
        }
        if (scratch) {
            return NULL;
        }
        rd__texlock_wait(); /* the ones freed beside a picture's reads, then the oldest */
        evict();
    }
    return NULL;
}

/* A mesh meshAlloc gave and its caller filled goes live (rd_beside.h; the
 * mesh's id) */
static void meshLiveNow(void *data)
{
    const uint32_t id = *(const uint32_t *)data;
    RdMeshRec *m = &g_rd.meshes[(id & 0xFFFF) - 1];
    if (m->mine && m->gen == id >> 16) {
        m->mine = 0;
        meshLiveSet(m, 1);
    }
}

static void meshLive(uint32_t id, const RdMeshRec *m)
{
    uint32_t *op =
        rd__beside(meshLiveNow, sizeof(id),
                   (size_t)m->vertexCount * m->qwPerVertex * 16 + (size_t)m->indexCount * 4, true);
    if (op) {
        *op = id;
    } else {
        meshLiveNow(&id);
    }
}

/* ------------------------------------------------- coplanar overlaps
 *
 * The near railing's lattice (st13b_p3, one code-32 draw: ATE GREATER 0x60,
 * AFAIL FB_ONLY, Z GEQUAL with Z write, ABE) is double sided: each panel's
 * front strips and then its back strips, the same five corners split along
 * other diagonals, and a corner whose UV is off the panel's mapping by two
 * texels, so the two faces show the wires two texels apart.  In the model
 * the faces are one plane, and with exact depths the GS's GEQUAL would let
 * the later face pass over the earlier at every pixel.  ftoi4 rounds every
 * vertex's X, Y and Z on its own, though, so the two triangulations' depths
 * differ by up to (|dZ/dX| + |dZ/dY|) / 8 + 2 GS units either way, and which
 * face wins, region by region, flips with sub-pixel camera motion (the
 * user's dumps: from one frame to the next the earlier face won 0 then 42%
 * of the panel): the wires and the dark FB_ONLY fringes of the two copies
 * took turns, the shimmer.  A triangle that overlaps an earlier one of its
 * mesh in the same plane carries ICO_VU_MARK_LATER (RdMeshRec.kickMark,
 * the mark bytes the draw binds after its stream), and vu_later_out raises
 * its depth by more than that bound: the later face wins every frame, the
 * picture of an exact GS.
 *
 * Candidates are the earlier triangles that share a corner position with
 * the triangle (double-sided faces share all their corners), tested in
 * double: every corner within 1/1000 of the longer triangle's longest edge
 * of the earlier triangle's plane, and the two overlapping in that plane by
 * more than that on every separating axis (triangles that only share an
 * edge or a corner do not).  Only the prelit and lit layouts, whose first
 * quadword is the position the static programs transform; the
 * interpolation's scratch meshes take their source's list
 * (rd__vu_mesh_copy_marks), and a morph (rd_update_vu_mesh) keeps the marks
 * of the creation stream. */

typedef struct OvlTri {
    double p[3][3];
} OvlTri;

static double ovlDot(const double *a, const double *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void ovlSub(const double *a, const double *b, double *o)
{
    o[0] = a[0] - b[0];
    o[1] = a[1] - b[1];
    o[2] = a[2] - b[2];
}

static double ovlLongest(const OvlTri *t)
{
    double e = 0.0, d[3];
    for (int i = 0; i < 3; i++) {
        ovlSub(t->p[(i + 1) % 3], t->p[i], d);
        const double l = ovlDot(d, d);
        e = l > e ? l : e;
    }
    return sqrt(e);
}

/* whether t overlaps s (earlier) in s's plane */
static bool ovlCoplanarOverlap(const OvlTri *s, const OvlTri *t)
{
    double e1[3], e2[3], n[3], d[3];
    ovlSub(s->p[1], s->p[0], e1);
    ovlSub(s->p[2], s->p[0], e2);
    n[0] = e1[1] * e2[2] - e1[2] * e2[1];
    n[1] = e1[2] * e2[0] - e1[0] * e2[2];
    n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    const double ls = ovlLongest(s), lt = ovlLongest(t);
    const double len = ls > lt ? ls : lt, nn = sqrt(ovlDot(n, n));
    if (!(len > 0.0) || !(nn > 1e-9 * ls * ls)) {
        return false; /* degenerate */
    }
    const double tol = 1e-3 * len;
    for (int k = 0; k < 3; k++) {
        ovlSub(t->p[k], s->p[0], d);
        if (fabs(ovlDot(n, d)) > tol * nn) {
            return false;
        }
    }
    /* the plane without its dominant axis; then the six edge normals */
    const int ax = fabs(n[0]) >= fabs(n[1]) && fabs(n[0]) >= fabs(n[2]) ? 0
                   : fabs(n[1]) >= fabs(n[2])                           ? 1
                                                                        : 2;
    const int u = ax == 0 ? 1 : 0, v = ax == 2 ? 1 : 2;
    double a[3][2], b[3][2];
    for (int k = 0; k < 3; k++) {
        a[k][0] = s->p[k][u];
        a[k][1] = s->p[k][v];
        b[k][0] = t->p[k][u];
        b[k][1] = t->p[k][v];
    }
    for (int tri = 0; tri < 2; tri++) {
        const double (*e)[2] = tri == 0 ? a : b;
        for (int i = 0; i < 3; i++) {
            const double nx = e[i][1] - e[(i + 1) % 3][1], ny = e[(i + 1) % 3][0] - e[i][0];
            const double nl = sqrt(nx * nx + ny * ny);
            if (!(nl > 0.0)) {
                continue;
            }
            double a0 = 1e300, a1 = -1e300, b0 = 1e300, b1 = -1e300;
            for (int k = 0; k < 3; k++) {
                const double pa = a[k][0] * nx + a[k][1] * ny, pb = b[k][0] * nx + b[k][1] * ny;
                a0 = pa < a0 ? pa : a0;
                a1 = pa > a1 ? pa : a1;
                b0 = pb < b0 ? pb : b0;
                b1 = pb > b1 ? pb : b1;
            }
            const double lo = a0 > b0 ? a0 : b0, hi = a1 < b1 ? a1 : b1;
            if (hi - lo <= tol * nl) {
                return false; /* separated, or only touching */
            }
        }
    }
    return true;
}

static uint32_t ovlHash(const float *p)
{
    uint32_t w[3];
    memcpy(w, p, sizeof(w));
    uint32_t h = w[0] * 0x9E3779B1u;
    h = (h ^ (h >> 15) ^ w[1]) * 0x85EBCA77u;
    h = (h ^ (h >> 13) ^ w[2]) * 0xC2B2AE3Du;
    return h ^ (h >> 16);
}

/* mark into the byte of kick k (RdMeshRec.kickMark, made at the
 * mesh's vertex count when the first mark comes); false on no memory */
static bool markKick(RdMeshRec *m, uint32_t k, uint8_t mark)
{
    if (k >= m->vertexCount) {
        return true;
    }
    if (!m->kickMark) {
        m->kickMark = calloc(m->vertexCount ? m->vertexCount : 1u, 1);
        if (!m->kickMark) {
            return false;
        }
        m->markCount = m->vertexCount;
    }
    if (k < m->markCount) {
        m->kickMark[k] |= mark;
    }
    return true;
}

void rd__mesh_write_marks(const RdMeshRec *m, uint8_t *dst)
{
    const size_t bytes = (size_t)rd__mesh_mark_qw(m) * 16u;
    if (!bytes) {
        return;
    }
    const size_t n = m->markCount < bytes ? m->markCount : bytes;
    memcpy(dst, m->kickMark, n);
    memset(dst + n, 0, bytes - n);
}

/* ICO_VU_MARK_LATER for m's stream and index list (no marks when no
 * triangle overlaps an earlier one, or on no memory); the first of the
 * marks, so it starts them afresh */
static void markLaterOverlaps(RdMeshRec *m)
{
    free(m->kickMark);
    m->kickMark = NULL;
    m->markCount = 0;
    const uint32_t nt = m->indexCount / 3, qpv = m->qwPerVertex;
    if (nt < 2 || (qpv != RD_VU_QW_PRELIT && qpv != RD_VU_QW_LIT) ||
        m->vertexCount >= ICO_VU_INDEX_KICK_LIMIT) {
        return;
    }
    /* a corner position (its float bits) to the triangles at it so far */
    uint32_t cap = 16;
    while (cap < nt * 6u && cap < (1u << 28)) {
        cap <<= 1;
    }

    typedef struct Slot {
        float key[3];
        int32_t head; /* -1: empty slot */
    } Slot;

    typedef struct Link {
        uint32_t tri;
        int32_t next;
    } Link;

    Slot *slot = malloc((size_t)cap * sizeof(Slot));
    Link *link = malloc((size_t)nt * 3 * sizeof(Link));
    uint32_t *seen = malloc((size_t)nt * sizeof(uint32_t));
    if (!slot || !link || !seen) {
        goto done;
    }
    for (uint32_t i = 0; i < cap; i++) {
        slot[i].head = -1;
    }
    for (uint32_t i = 0; i < nt; i++) {
        seen[i] = UINT32_MAX;
    }
    uint32_t links = 0;
    for (uint32_t t = 0; t < nt; t++) {
        const uint32_t kick = m->index[t * 3] / 4u;
        if (kick < 2 || kick >= m->vertexCount) {
            continue;
        }
        OvlTri tt;
        const float *pos[3];
        for (int k = 0; k < 3; k++) {
            pos[k] = m->stream[(size_t)(kick - 2u + (uint32_t)k) * qpv];
            for (int c = 0; c < 3; c++) {
                tt.p[k][c] = (double)pos[k][c];
            }
        }
        bool later = false;
        uint32_t at[3];
        for (int k = 0; k < 3; k++) {
            uint32_t h = ovlHash(pos[k]) & (cap - 1);
            while (slot[h].head >= 0 && memcmp(slot[h].key, pos[k], sizeof(slot[h].key)) != 0) {
                h = (h + 1) & (cap - 1);
            }
            at[k] = h;
            for (int32_t l = slot[h].head; l >= 0 && !later; l = link[l].next) {
                const uint32_t s = link[l].tri;
                if (seen[s] == t) {
                    continue;
                }
                seen[s] = t;
                const uint32_t sk = m->index[s * 3] / 4u;
                OvlTri ss;
                for (int j = 0; j < 3; j++) {
                    const float *q = m->stream[(size_t)(sk - 2u + (uint32_t)j) * qpv];
                    for (int c = 0; c < 3; c++) {
                        ss.p[j][c] = (double)q[c];
                    }
                }
                later = ovlCoplanarOverlap(&ss, &tt);
            }
        }
        if (later && !markKick(m, kick, ICO_VU_MARK_LATER)) {
            free(m->kickMark);
            m->kickMark = NULL;
            m->markCount = 0;
            goto done;
        }
        for (int k = 0; k < 3; k++) {
            if (slot[at[k]].head < 0) {
                memcpy(slot[at[k]].key, pos[k], sizeof(slot[at[k]].key));
            }
            link[links].tri = t;
            link[links].next = slot[at[k]].head;
            slot[at[k]].head = (int32_t)links++;
        }
    }
done:
    free(slot);
    free(link);
    free(seen);
}

/* ------------------------------------------------- the content table
 *
 * rd_content_hide.c lists the stage geometry made for the PS2's 4:3 picture
 * by the stream bits of its black corners; a triangle whose three vertices
 * are black corners of one entry carries the entry's verb as a mark
 * (ICO_VU_MARK_HIDE in RdMeshRec.kickMark), the index list untouched. */

/* the verbs applied: the table's, or an override (rd__content_hide_set);
 * s_verbSet once the environment has been read or a spec given */
static RdHideVerb s_verb[RD_CONTENT_HIDE_MAX];
static int s_verbSet;

static int parseVerb(const char *t, size_t n, RdHideVerb *v)
{
    static const struct {
        const char *name;
        RdHideVerb verb;
    } kVerbs[] = {{"off", RD_HIDE_OFF}, {"hide", RD_HIDE}};

    for (size_t i = 0; i < sizeof(kVerbs) / sizeof(kVerbs[0]); i++) {
        if (strlen(kVerbs[i].name) == n && strncmp(t, kVerbs[i].name, n) == 0) {
            *v = kVerbs[i].verb;
            return 1;
        }
    }
    return 0;
}

bool rd__content_hide_set(const char *spec)
{
    rd__hold_mesh_changed(); /* what the meshes draw may change (rd_hold.h) */
    const int n =
        rd__content_hide_count < RD_CONTENT_HIDE_MAX ? rd__content_hide_count : RD_CONTENT_HIDE_MAX;
    RdHideVerb v[RD_CONTENT_HIDE_MAX];
    for (int i = 0; i < n; i++) {
        v[i] = rd__content_hide[i].verb;
    }
    for (const char *t = spec; t && *t;) {
        const char *end = strchr(t, ',');
        const size_t len = end ? (size_t)(end - t) : strlen(t);
        const char *eq = memchr(t, '=', len);
        RdHideVerb verb;
        if (eq) {
            char *stop = NULL;
            const long e = strtol(t, &stop, 10);
            if (stop != eq || e < 0 || e >= n ||
                !parseVerb(eq + 1, len - (size_t)(eq + 1 - t), &verb)) {
                return false;
            }
            v[e] = verb;
        } else if (len == 5 && strncmp(t, "table", 5) == 0) {
            for (int i = 0; i < n; i++) {
                v[i] = rd__content_hide[i].verb;
            }
        } else if (parseVerb(t, len, &verb)) {
            for (int i = 0; i < n; i++) {
                v[i] = verb;
            }
        } else {
            return false;
        }
        t = end ? end + 1 : t + len;
    }
    memcpy(s_verb, v, (size_t)n * sizeof(v[0]));
    s_verbSet = 1;
    return true;
}

RdHideVerb rd__content_hide_verb(int i)
{
    if (!s_verbSet) {
        const char *e = getenv("ICO_RD_CONTENT_HIDE");
        if (!rd__content_hide_set(e)) {
            fprintf(stderr, "rd: ICO_RD_CONTENT_HIDE=\"%s\" not understood: the table as listed\n",
                    e);
            rd__content_hide_set(NULL);
        }
    }
    return i >= 0 && i < rd__content_hide_count && i < RD_CONTENT_HIDE_MAX ? s_verb[i]
                                                                           : RD_HIDE_OFF;
}

/* the entry that vertex v of m is a black corner of (-1: none) */
static int contentEntryOf(const RdMeshRec *m, uint32_t v)
{
    const float *q = m->stream[(size_t)v * m->qwPerVertex];
    const float *col = m->stream[(size_t)v * m->qwPerVertex + m->qwPerVertex - 1u];
    if (col[0] != 0.0f || col[1] != 0.0f || col[2] != 0.0f) {
        return -1;
    }
    uint32_t bits[3];
    memcpy(bits, q, sizeof(bits));
    for (int p = 0; p < rd__content_hide_count; p++) {
        for (uint32_t c = 0; c < rd__content_hide[p].count; c++) {
            if (memcmp(bits, rd__content_hide[p].corner[c], sizeof(bits)) == 0) {
                return p;
            }
        }
    }
    return -1;
}

/* ICO_VU_MARK_HIDE on every triangle of a listed entry whose verb is not
 * off.  The colour is the layout's last quadword (prelit 2,
 * lit 3). */
static void markContentHidden(RdMeshRec *m)
{
    const uint32_t nt = m->indexCount / 3, qpv = m->qwPerVertex;
    if (qpv != RD_VU_QW_PRELIT && qpv != RD_VU_QW_LIT) {
        return;
    }
    if (m->vertexCount >= ICO_VU_INDEX_KICK_LIMIT) {
        return;
    }
    for (uint32_t t = 0; t < nt; t++) {
        const uint32_t kick = m->index[t * 3] / 4u;
        if (kick < 2 || kick >= m->vertexCount) {
            continue;
        }
        const int p = contentEntryOf(m, kick - 2u);
        if (p < 0 || contentEntryOf(m, kick - 1u) != p || contentEntryOf(m, kick) != p) {
            continue;
        }
        const RdHideVerb verb = rd__content_hide_verb(p);
        if (verb == RD_HIDE_OFF) {
            continue;
        }
        if (!markKick(m, kick, ICO_VU_MARK_HIDE)) {
            return;
        }
    }
}

/* ---------------------------------------------- the content table's sheets
 *
 * rd_content_extend.c lists the stage overlays made to cover the PS2's 4:3
 * picture (a sheet of tiles in front of the camera) by the bits of their
 * stream; a listed mesh gets whole tiles appended around it when it is made
 * (extendSheet), in its one batch, so that every draw of it covers the
 * native frame.  The mesh's own vertices and triangles come first and stay
 * as they are: the marks of the original triangles (markLaterOverlaps looks
 * only at earlier triangles; the tiles share edges, not area, with the
 * sheet) do not change. */

static RdExtendVerb s_extVerb[RD_CONTENT_EXTEND_MAX];
static int s_extVerbSet;

static int parseExtendVerb(const char *t, size_t n, RdExtendVerb *v)
{
    if (n == 3 && strncmp(t, "off", 3) == 0) {
        *v = RD_EXTEND_OFF;
        return 1;
    }
    if (n == 5 && strncmp(t, "tiles", 5) == 0) {
        *v = RD_EXTEND_TILES;
        return 1;
    }
    return 0;
}

bool rd__content_extend_set(const char *spec)
{
    rd__hold_mesh_changed(); /* what the meshes draw may change (rd_hold.h) */
    const int n = rd__content_extend_count < RD_CONTENT_EXTEND_MAX ? rd__content_extend_count
                                                                   : RD_CONTENT_EXTEND_MAX;
    RdExtendVerb v[RD_CONTENT_EXTEND_MAX];
    for (int i = 0; i < n; i++) {
        v[i] = rd__content_extend[i].verb;
    }
    for (const char *t = spec; t && *t;) {
        const char *end = strchr(t, ',');
        const size_t len = end ? (size_t)(end - t) : strlen(t);
        const char *eq = memchr(t, '=', len);
        RdExtendVerb verb;
        if (eq) {
            char *stop = NULL;
            const long e = strtol(t, &stop, 10);
            if (stop != eq || e < 0 || e >= n ||
                !parseExtendVerb(eq + 1, len - (size_t)(eq + 1 - t), &verb)) {
                return false;
            }
            v[e] = verb;
        } else if (len == 5 && strncmp(t, "table", 5) == 0) {
            for (int i = 0; i < n; i++) {
                v[i] = rd__content_extend[i].verb;
            }
        } else if (parseExtendVerb(t, len, &verb)) {
            for (int i = 0; i < n; i++) {
                v[i] = verb;
            }
        } else {
            return false;
        }
        t = end ? end + 1 : t + len;
    }
    memcpy(s_extVerb, v, (size_t)n * sizeof(v[0]));
    s_extVerbSet = 1;
    return true;
}

RdExtendVerb rd__content_extend_verb(int i)
{
    if (!s_extVerbSet) {
        const char *e = getenv("ICO_RD_CONTENT_EXTEND");
        if (!rd__content_extend_set(e)) {
            fprintf(stderr,
                    "rd: ICO_RD_CONTENT_EXTEND=\"%s\" not understood: the table as listed\n", e);
            rd__content_extend_set(NULL);
        }
    }
    return i >= 0 && i < rd__content_extend_count && i < RD_CONTENT_EXTEND_MAX ? s_extVerb[i]
                                                                               : RD_EXTEND_OFF;
}

/* One tile of a sheet: its first vertex, its rectangle and the U at its
   left and right edges, the V at its top and bottom ones */
typedef struct SheetTile {
    uint32_t first;
    float x0, x1, y0, y1, u0, u1, v0, v1;
} SheetTile;

/* a sheet's tiles at most, and the tiles appended across or down a side at
   most (the appended tiles then number at most
   2 cols nt + 2 rows (nt + 2 cols nt)) */
#define SHEET_TILES_MAX 16u
#define SHEET_REPEAT_MAX 4u
#define SHEET_ADDS_MAX                                                                             \
    (2u * SHEET_REPEAT_MAX * SHEET_TILES_MAX +                                                     \
     2u * SHEET_REPEAT_MAX * (SHEET_TILES_MAX + 2u * SHEET_REPEAT_MAX * SHEET_TILES_MAX))

/* tile t of the stream (vertices 4t..4t+3) as a SheetTile: false when the
   strip is not an axis-aligned rectangle in one plane with its U a
   function of x alone and its V of y alone */
static bool sheetTile(const float (*stream)[4], uint32_t qpv, uint32_t t, SheetTile *o)
{
    const uint32_t stAt = qpv - 2u;
    const float *p0 = stream[(size_t)t * 4u * qpv];
    o->first = t * 4u;
    o->x0 = o->x1 = p0[0];
    o->y0 = o->y1 = p0[1];
    for (uint32_t k = 0; k < 4; k++) {
        const float *p = stream[(size_t)(t * 4u + k) * qpv];
        const float *st = stream[(size_t)(t * 4u + k) * qpv + stAt];
        if ((k == 0) != (st[3] < 1.0f) || p[2] != p0[2] || p[3] != p0[3]) {
            return false; /* not one 4-vertex strip in one plane */
        }
        o->x0 = p[0] < o->x0 ? p[0] : o->x0;
        o->x1 = p[0] > o->x1 ? p[0] : o->x1;
        o->y0 = p[1] < o->y0 ? p[1] : o->y0;
        o->y1 = p[1] > o->y1 ? p[1] : o->y1;
    }
    if (!(o->x0 < o->x1) || !(o->y0 < o->y1)) {
        return false;
    }
    unsigned corners = 0, seenU = 0, seenV = 0;
    for (uint32_t k = 0; k < 4; k++) {
        const float *p = stream[(size_t)(t * 4u + k) * qpv];
        const float *st = stream[(size_t)(t * 4u + k) * qpv + stAt];
        const int right = p[0] == o->x1, bottom = p[1] == o->y1;
        if ((!right && p[0] != o->x0) || (!bottom && p[1] != o->y0)) {
            return false;
        }
        corners |= 1u << (right + 2 * bottom);
        float *u = right ? &o->u1 : &o->u0, *v = bottom ? &o->v1 : &o->v0;
        if ((seenU & (1u << right)) && *u != st[0]) {
            return false;
        }
        if ((seenV & (1u << bottom)) && *v != st[1]) {
            return false;
        }
        *u = st[0];
        *v = st[1];
        seenU |= 1u << right;
        seenV |= 1u << bottom;
    }
    return corners == 15u;
}

uint32_t rd__sheet_tiles(const float (*stream)[4], uint32_t vertexCount, uint32_t qwPerVertex,
                         uint32_t cols, uint32_t rows, float (*out)[4], uint32_t cap)
{
    const uint32_t qpv = qwPerVertex, nt = vertexCount / 4u;
    if (!stream || (qpv != RD_VU_QW_PRELIT && qpv != RD_VU_QW_LIT) || vertexCount == 0 ||
        vertexCount % 4u != 0 || nt > SHEET_TILES_MAX || cols > SHEET_REPEAT_MAX ||
        rows > SHEET_REPEAT_MAX) {
        return 0;
    }
    SheetTile tile[SHEET_TILES_MAX];
    float bx0 = 0.0f, bx1 = 0.0f, by0 = 0.0f, by1 = 0.0f;
    for (uint32_t t = 0; t < nt; t++) {
        if (!sheetTile(stream, qpv, t, &tile[t])) {
            return 0;
        }
        const SheetTile *a = &tile[t];
        if (t > 0 && (a->x1 - a->x0 != tile[0].x1 - tile[0].x0 ||
                      a->y1 - a->y0 != tile[0].y1 - tile[0].y0)) {
            return 0; /* tiles of one size */
        }
        bx0 = t == 0 || a->x0 < bx0 ? a->x0 : bx0;
        bx1 = t == 0 || a->x1 > bx1 ? a->x1 : bx1;
        by0 = t == 0 || a->y0 < by0 ? a->y0 : by0;
        by1 = t == 0 || a->y1 > by1 ? a->y1 : by1;
    }
    /* outward: away from the model's origin (a quadrant sheet), both ways
       on an axis the sheet is centred on */
    const float cx = bx0 + bx1, cy = by0 + by1;
    const int dirX[2] = {cx <= 0.0f ? -1 : 0, cx >= 0.0f ? 1 : 0};
    const int dirY[2] = {cy <= 0.0f ? -1 : 0, cy >= 0.0f ? 1 : 0};

    /* the tiles to append: a source tile and its shift in whole tiles;
       first the columns, then the rows below and above everything */
    typedef struct {
        uint32_t src;
        int sx, sy;
    } Add;

    Add add[SHEET_ADDS_MAX];
    uint32_t na = 0;
    for (int a = 0; a < 2; a++) {
        const int d = dirX[a];
        for (uint32_t t = 0; d != 0 && t < nt; t++) {
            if ((d < 0 && tile[t].x0 != bx0) || (d > 0 && tile[t].x1 != bx1)) {
                continue;
            }
            for (uint32_t k = 1; k <= cols; k++) {
                add[na++] = (Add){t, d * (int)k, 0};
            }
        }
    }
    const uint32_t colAdds = na;
    for (int a = 0; a < 2; a++) {
        const int d = dirY[a];
        for (uint32_t i = 0; d != 0 && i < nt + colAdds; i++) {
            const Add base = i < nt ? (Add){i, 0, 0} : add[i - nt];
            const SheetTile *s = &tile[base.src];
            if ((d < 0 && s->y0 != by0) || (d > 0 && s->y1 != by1)) {
                continue;
            }
            for (uint32_t k = 1; k <= rows; k++) {
                add[na++] = (Add){base.src, base.sx, d * (int)k};
            }
        }
    }
    const uint32_t nv = na * 4u;
    if (!out) {
        return nv;
    }
    if (nv > cap) {
        return 0;
    }
    const uint32_t stAt = qpv - 2u;
    for (uint32_t i = 0; i < na; i++) {
        const SheetTile *s = &tile[add[i].src];
        const float dx = (float)add[i].sx * (s->x1 - s->x0),
                    dy = (float)add[i].sy * (s->y1 - s->y0);
        const float du = (float)add[i].sx * (s->u1 - s->u0),
                    dv = (float)add[i].sy * (s->v1 - s->v0);
        for (uint32_t k = 0; k < 4; k++) {
            float (*o)[4] = out + (size_t)(i * 4u + k) * qpv;
            memcpy(o, stream[(size_t)(s->first + k) * qpv], (size_t)qpv * 16);
            o[0][0] += dx;
            o[0][1] += dy;
            o[stAt][0] += du;
            o[stAt][1] += dv;
        }
    }
    return nv;
}

/* the entry m's creation stream is listed as (-1: none) */
static int contentSheetOf(const RdMeshRec *m)
{
    uint64_t h = 0;
    int hashed = 0;
    for (int e = 0; e < rd__content_extend_count; e++) {
        const RdContentExtend *x = &rd__content_extend[e];
        if (x->vertexCount != m->vertexCount || x->qwPerVertex != m->qwPerVertex) {
            continue;
        }
        if (!hashed) {
            h = xxh3_64(m->stream, (size_t)m->vertexCount * m->qwPerVertex * 16);
            hashed = 1;
        }
        if (h == x->streamHash) {
            return e;
        }
    }
    return -1;
}

static uint32_t batchIndices(const float (*stream)[4], uint32_t qpv, uint32_t v, uint32_t n,
                             uint32_t *index);

/* The tiles of a listed sheet appended to m (one batch, its index list the
 * static kicks of the stream): the stream, the index list and the batch
 * grow; m->tiledFrom keeps the stream's own vertex count. */
static void extendSheet(RdMeshRec *m)
{
    if (!m->vu || m->batchCount != 1 || m->batches[0].firstVertex != 0 ||
        m->batches[0].vertexCount != m->vertexCount || m->batches[0].firstIndex != 0 ||
        m->batches[0].indexCount != m->indexCount) {
        return;
    }
    const int e = contentSheetOf(m);
    if (e < 0 || rd__content_extend_verb(e) != RD_EXTEND_TILES) {
        return;
    }
    const RdContentExtend *x = &rd__content_extend[e];
    const uint32_t nv = m->vertexCount, qpv = m->qwPerVertex;
    const uint32_t add =
        rd__sheet_tiles((const float (*)[4])m->stream, nv, qpv, x->cols, x->rows, NULL, 0);
    if (add == 0 || (uint64_t)nv + add >= ICO_VU_INDEX_KICK_LIMIT) {
        rd__log("content table: %s matches entry %d but is not a sheet of tiles", m->name, e);
        return;
    }
    float (*stream)[4] = realloc(m->stream, (size_t)(nv + add) * qpv * 16);
    if (!stream) {
        return;
    }
    m->stream = stream;
    /* two triangles a 4-vertex strip */
    uint32_t *index = realloc(m->index, ((size_t)m->indexCount + add / 4u * 6u) * 4);
    if (!index) {
        return;
    }
    m->index = index;
    rd__sheet_tiles((const float (*)[4])stream, nv, qpv, x->cols, x->rows,
                    stream + (size_t)nv * qpv, add);
    const uint32_t ni =
        batchIndices((const float (*)[4])stream, qpv, nv, add, index + m->indexCount);
    m->vertexCount = nv + add;
    m->indexCount += ni;
    m->batches[0].vertexCount = m->vertexCount;
    m->batches[0].indexCount = m->indexCount;
    m->tiledFrom = nv;
    m->tiledIndexFrom = m->indexCount - ni;
    m->tileCols = x->cols;
    m->tileRows = x->rows;
}

/* out of the box the game's own triangles only (rd_internal.h): the PS2's
   picture holds no appended tile, by construction */
uint32_t rd__vu_sheet_end(const RdMeshRec *m, uint32_t end, bool extended)
{
    return m && m->tiledFrom && !extended && end > m->tiledIndexFrom ? m->tiledIndexFrom : end;
}

/* rd_update_vu_mesh wrote the sheet's own vertices: its tiles laid again
 * from them (an unchanged layout gives the same count; any other leaves
 * them on one point, drawn nowhere) */
static void retileSheet(const RdMeshRec *m, float (*mem)[4])
{
    const uint32_t qpv = m->qwPerVertex, nv = m->tiledFrom, add = m->vertexCount - nv;
    float (*tiles)[4] = mem + (size_t)nv * qpv;
    if (rd__sheet_tiles((const float (*)[4])mem, nv, qpv, m->tileCols, m->tileRows, tiles, add) !=
        add) {
        for (uint32_t v = 0; v < add; v++) {
            memcpy(tiles[(size_t)v * qpv], mem[0], (size_t)qpv * 16);
        }
    }
}

/* ------------------------------------------------ joined strips
 *
 * The region rule's card test (RENDER.md "Strip joining"; vu_common.hlsli
 * vu_region_rule): out of the box a triangle the region test drops is not
 * drawn where it reaches the camera's picture, as on the PS2; in any other
 * state (Enhanced, wider than 4:3, scaled up) it is drawn, clipped, unless
 * it belongs to a card: a free-standing strip none of whose triangles
 * passes the test.  A strip is joined when one of its vertex positions (the
 * float bits of x, y, z) is a vertex position of another strip of the mesh
 * that is not its double-sided copy (a strip of a different shape: the
 * sorted list of positions differs); else it is free-standing.  The
 * opening's tree card (st26a_near) is a free-standing strip, one of twelve
 * free-standing quads of its draw; a wall's or a plank's strip shares its
 * edges with the rest of the surface (the old bridge's plank faces at
 * 48:9, st08a_p4), and is drawn.  Every triangle of a joined
 * strip carries ICO_VU_MARK_JOINED (RdMeshRec.kickMark).  A strip
 * starts at a vertex whose ST.w is below 1 (the strip flag; ST is the
 * second-last quadword) or at its batch's first vertex, as the static kicks
 * see it (batchIndices).  The prelit, lit and skinned layouts, whose first
 * quadword is the model-space position; a morph (rd_update_vu_mesh) keeps
 * the marks of the creation stream. */

typedef struct JoinPos {
    uint32_t bits[3];
} JoinPos;

static int joinPosCmp(const void *a, const void *b)
{
    return memcmp(a, b, sizeof(JoinPos));
}

/* Whether m's layout has the strip marks: the prelit, lit and skinned
 * streams, a strip flag per vertex */
static bool joinLayout(const RdMeshRec *m)
{
    const uint32_t qpv = m->qwPerVertex;
    return m->vu && m->indexCount >= 3 && m->vertexCount >= 3 &&
           m->vertexCount < ICO_VU_INDEX_KICK_LIMIT &&
           (qpv == RD_VU_QW_PRELIT || qpv == RD_VU_QW_LIT || qpv == RD_VU_QW_SKIN);
}

/* The strips of the n meshes ms joined over all of them: a strip of one
 * mesh is joined by a strip of another shape in any of them (the card test over a
 * part, rd__mesh_join_part).  The marks are added; true when one was. */
static bool joinStrips(RdMeshRec *const *ms, uint32_t n)
{
    uint64_t total = 0;
    for (uint32_t k = 0; k < n; k++) {
        if (joinLayout(ms[k])) {
            total += ms[k]->vertexCount;
        }
    }
    if (total < 3 || total >= (1u << 28)) {
        return false;
    }
    const uint32_t nv = (uint32_t)total;
    uint32_t cap = 16;
    while (cap < nv * 2u && cap < (1u << 29)) {
        cap <<= 1;
    }

    typedef struct Slot {
        float key[3];
        uint32_t first, other; /* the first strip at the position, the first of another shape;
                                  UINT32_MAX: none */
    } Slot;

    uint32_t *stripOf = calloc(nv, sizeof(uint32_t));
    uint32_t *stripAt = malloc(((size_t)nv + 1) * sizeof(uint32_t)); /* first vertex */
    JoinPos *sorted = malloc((size_t)nv * sizeof(JoinPos)); /* each strip's positions, sorted */
    const float **posOf = malloc((size_t)nv * sizeof(*posOf));
    uint32_t *base = malloc(((size_t)n + 1) * sizeof(uint32_t)); /* mesh k's first vertex */
    Slot *slot = malloc((size_t)cap * sizeof(Slot));
    uint8_t *joined = NULL;
    bool changed = false;
    if (!stripOf || !stripAt || !sorted || !posOf || !base || !slot) {
        goto done;
    }
    /* the strips: runs of consecutive vertices, in stream order, mesh after
     * mesh (vertex g of the whole is vertex g - base[k] of mesh k) */
    uint32_t strips = 0, at = 0;
    for (uint32_t k = 0; k < n; k++) {
        RdMeshRec *m = ms[k];
        base[k] = at;
        if (!joinLayout(m)) {
            continue;
        }
        const uint32_t qpv = m->qwPerVertex, mv = m->vertexCount;
        uint32_t covered = 0;
        for (uint32_t b = 0; b < m->batchCount; b++) {
            const uint32_t first = m->batches[b].firstVertex;
            if (first != covered || first + m->batches[b].vertexCount > mv) {
                break;
            }
            covered = first + m->batches[b].vertexCount;
        }
        if (covered != mv) {
            /* not one run of the stream: no marks for this mesh, its
             * vertices one strip that stands for nothing */
            stripAt[strips++] = at;
            for (uint32_t v = 0; v < mv; v++) {
                stripOf[at + v] = strips - 1u;
                posOf[at + v] = NULL;
                memset(sorted[at + v].bits, 0, sizeof(sorted[0].bits));
            }
            at += mv;
            continue;
        }
        for (uint32_t b = 0; b < m->batchCount; b++) {
            const uint32_t first = m->batches[b].firstVertex;
            const uint32_t end = first + m->batches[b].vertexCount;
            for (uint32_t v = first; v < end; v++) {
                if (v == first || m->stream[(size_t)v * qpv + qpv - 2u][3] < 1.0f) {
                    stripAt[strips++] = at + v;
                }
                stripOf[at + v] = strips - 1u;
                posOf[at + v] = m->stream[(size_t)v * qpv];
                memcpy(sorted[at + v].bits, posOf[at + v], sizeof(sorted[0].bits));
            }
        }
        at += mv;
    }
    base[n] = at;
    if (strips == 0) {
        goto done;
    }
    stripAt[strips] = nv;
    for (uint32_t i = 0; i < strips; i++) {
        qsort(&sorted[stripAt[i]], stripAt[i + 1] - stripAt[i], sizeof(JoinPos), joinPosCmp);
    }
    joined = calloc(strips, 1);
    if (!joined) {
        goto done;
    }
    for (uint32_t i = 0; i < cap; i++) {
        slot[i].first = slot[i].other = UINT32_MAX;
    }
#define JOIN_SAME(a, b)                                                                            \
    ((a) == (b) || (stripAt[(a) + 1] - stripAt[a] == stripAt[(b) + 1] - stripAt[b] &&              \
                    memcmp(&sorted[stripAt[a]], &sorted[stripAt[b]],                               \
                           (size_t)(stripAt[(a) + 1] - stripAt[a]) * sizeof(JoinPos)) == 0))
    /* pass 1: per position, the first strip and the first of another shape */
    for (uint32_t v = 0; v < nv; v++) {
        const float *pos = posOf[v];
        if (!pos) {
            continue;
        }
        uint32_t h = ovlHash(pos) & (cap - 1);
        while (slot[h].first != UINT32_MAX && memcmp(slot[h].key, pos, sizeof(slot[h].key)) != 0) {
            h = (h + 1) & (cap - 1);
        }
        const uint32_t x = stripOf[v];
        if (slot[h].first == UINT32_MAX) {
            memcpy(slot[h].key, pos, sizeof(slot[h].key));
            slot[h].first = x;
        } else if (slot[h].other == UINT32_MAX && !JOIN_SAME(slot[h].first, x)) {
            slot[h].other = x;
        }
    }
    /* pass 2: a strip is joined when a strip of another shape shares one
     * of its positions */
    bool any = false;
    for (uint32_t v = 0; v < nv; v++) {
        const float *pos = posOf[v];
        if (!pos) {
            continue;
        }
        uint32_t h = ovlHash(pos) & (cap - 1);
        while (memcmp(slot[h].key, pos, sizeof(slot[h].key)) != 0) {
            h = (h + 1) & (cap - 1);
        }
        const uint32_t x = stripOf[v];
        if (!JOIN_SAME(slot[h].first, x) ||
            (slot[h].other != UINT32_MAX && !JOIN_SAME(slot[h].other, x))) {
            joined[x] = 1;
            any = true;
        }
    }
#undef JOIN_SAME
    if (!any) {
        goto done;
    }
    for (uint32_t k = 0; k < n; k++) {
        RdMeshRec *m = ms[k];
        if (!joinLayout(m)) {
            continue;
        }
        const uint32_t mv = m->vertexCount, nt = m->indexCount / 3;
        for (uint32_t t = 0; t < nt; t++) {
            const uint32_t kick = m->index[t * 3] / 4u;
            if (kick < 2 || kick >= mv || !posOf[base[k] + kick] ||
                !joined[stripOf[base[k] + kick]]) {
                continue;
            }
            if ((rd__mesh_kick_mark(m, kick) & ICO_VU_MARK_JOINED) != 0) {
                continue;
            }
            if (!markKick(m, kick, ICO_VU_MARK_JOINED)) {
                break;
            }
            m->gpuDirty = m->gpuChunk != 0 ? 1 : m->gpuDirty;
            changed = true;
        }
    }
done:
    free(stripOf);
    free(stripAt);
    free(sorted);
    free(posOf);
    free(base);
    free(slot);
    free(joined);
    return changed;
}

static void markJoinedStrips(RdMeshRec *m)
{
    joinStrips(&m, 1);
}

/* ------------------------------------------------ the winding marks
 *
 * ICO_VU_MARK_FLIP (shader_consts.h; docs/port/VU1_PROGRAMS.md "The winding
 * mark"): the GS draws a strip's triangles k-2, k-1, k with the winding
 * alternating from one to the next (Packet.c pac_makeNormalStrip: a strip
 * is the run from a vertex whose ST.w is 0 to the next), and the disc's
 * strips start on either phase (rd_mesh_test's winding cases: 73 to 76 %
 * of the lit triangles on one, the rest on the other, strip by strip), so
 * no parity says which side of a triangle is its front.  Its normals do: a
 * triangle carries the mark when cross(b - a, c - a) of its corners k-2,
 * k-1, k in that order points away from na + nb + nc (their dot product
 * below 0, in double).  The EE computes it for every program when it
 * builds the packet, from the p2o strip records (a prelit part's stream
 * has no normals, its records do: every part on the disc has them) and
 * hands the table over (RdVuMeshDesc.facing: rd__mesh_set_facing); a lit
 * or skinned stream without a table takes it from the stream's own
 * normals (the same numbers: the stream's normal qword is the record's
 * normal); a prelit one without a table has none (facingFrom NONE: the
 * region rule's side bands are off for its draws, rd_replay_vu.c).  Every
 * kick of the index list is marked or not; a morph (rd_update_vu_mesh)
 * keeps the creation's marks, as the joined strips do. */
static bool windingFlip(const float *a, const float *b, const float *c, const float *na,
                        const float *nb, const float *nc)
{
    const double e1[3] = {(double)b[0] - a[0], (double)b[1] - a[1], (double)b[2] - a[2]};
    const double e2[3] = {(double)c[0] - a[0], (double)c[1] - a[1], (double)c[2] - a[2]};
    const double x[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                         e1[0] * e2[1] - e1[1] * e2[0]};
    double d = 0.0;
    for (int j = 0; j < 3; j++) {
        d += x[j] * ((double)na[j] + nb[j] + nc[j]);
    }
    return d < 0.0;
}

static void markWinding(RdMeshRec *m)
{
    m->facingFrom = RD_MESH_FACING_NONE;
    m->facingWhy = RD_VU_NOFACE_OTHER;
    if (!joinLayout(m)) {
        return;
    }
    const uint32_t qpv = m->qwPerVertex, nv = m->vertexCount;
    if (qpv != RD_VU_QW_LIT && qpv != RD_VU_QW_SKIN) {
        /* prelit: the EE's table (rd__mesh_set_facing, after this) or
         * nothing */
        m->facingWhy = qpv == RD_VU_QW_PRELIT ? RD_VU_NOFACE_NO_TABLE : RD_VU_NOFACE_OTHER;
        return;
    }
    for (uint32_t i = 0; i + 2 < m->indexCount; i += 3) {
        const uint32_t k = (m->index[i] & ICO_VU_INDEX_MASK) >> 2;
        if (k < 2 || k >= nv) {
            continue;
        }
        const float (*q)[4] = m->stream;
        const size_t a = (size_t)(k - 2) * qpv, b = (size_t)(k - 1) * qpv, c = (size_t)k * qpv;
        if (windingFlip(q[a], q[b], q[c], q[a + 1], q[b + 1], q[c + 1]) &&
            !markKick(m, k, ICO_VU_MARK_FLIP)) {
            return; /* no memory for the marks: none was made, nothing else lost */
        }
    }
    m->facingFrom = RD_MESH_FACING_NORMALS;
    m->facingWhy = 0;
}

bool rd__mesh_set_facing(RdMeshRec *m, const uint8_t *bits, uint32_t count)
{
    if (!m || !bits || !joinLayout(m) || m->tiledFrom != 0 || count != m->vertexCount) {
        return false;
    }
    const uint32_t nv = m->vertexCount;
    rd__hold_mesh_changed(); /* its facing table (rd_hold.h) */
    bool had = false;
    for (uint32_t k = 0; k < m->markCount; k++) {
        had |= (m->kickMark[k] & ICO_VU_MARK_FLIP) != 0;
        m->kickMark[k] &= (uint8_t)~ICO_VU_MARK_FLIP;
    }
    m->facingFrom = RD_MESH_FACING_NONE;
    bool any = false;
    for (uint32_t i = 0; i + 2 < m->indexCount; i += 3) {
        const uint32_t k = (m->index[i] & ICO_VU_INDEX_MASK) >> 2;
        if (k < 2 || k >= nv || ((bits[k >> 3] >> (k & 7u)) & 1u) == 0) {
            continue;
        }
        if (!markKick(m, k, ICO_VU_MARK_FLIP)) {
            /* no memory: no table, no normals' marks (none is left) */
            for (uint32_t j = 0; j < m->markCount; j++) {
                m->kickMark[j] &= (uint8_t)~ICO_VU_MARK_FLIP;
            }
            m->gpuDirty = m->gpuChunk != 0 ? 1 : m->gpuDirty;
            m->facingWhy = RD_VU_NOFACE_OTHER;
            return false;
        }
        any = true;
    }
    if ((had || any) && m->gpuChunk != 0) {
        m->gpuDirty = 1;
    }
    m->facingFrom = RD_MESH_FACING_TABLE;
    m->facingWhy = 0;
    return true;
}

bool rd__mesh_facing_bits(const RdMeshRec *m, uint8_t *out, uint32_t bytes)
{
    if (!m || m->facingFrom != RD_MESH_FACING_TABLE || bytes < (m->vertexCount + 7u) / 8u) {
        return false;
    }
    memset(out, 0, bytes);
    for (uint32_t k = 0; k < m->vertexCount && k < m->markCount; k++) {
        if ((m->kickMark[k] & ICO_VU_MARK_FLIP) != 0) {
            out[k >> 3] |= (uint8_t)(1u << (k & 7u));
        }
    }
    return true;
}

/* ------------------------------------------- the EE's facing tables
 * (rd_mesh.h rd_vu_facing_begin): the packet being built, and the tables
 * kept by mesh hash.  The game thread alone builds packets. */
typedef struct FacingBuild {
    uint8_t *bits;
    uint32_t cap, count;    /* bytes held, vertices so far */
    uint32_t inStrip;       /* vertices of the current strip so far */
    bool ok;                /* every vertex had a position and a normal */
    float p[2][3], n[2][3]; /* the strip's last two vertices */
} FacingBuild;

typedef struct FacingEntry {
    uint64_t hash; /* 0: an empty slot */
    uint8_t *bits;
    uint32_t count;
    bool conflict; /* two different tables under the hash: none */
} FacingEntry;

static FacingBuild s_facingBuild;
static FacingEntry *s_facing;
static uint32_t s_facingCap, s_facingUsed;
static uint64_t s_facingBytes;
static uint32_t s_facingVoid, s_facingConflicts;
/* the prelit packets built again without strip records and without a table
 * kept for their stream (rd_vu_facing_attach's miss line), and the times the
 * store was emptied past 32 MiB (the miss line's reason) */
static uint32_t s_facingMiss, s_facingEmptied;

uint32_t rd__vu_facing_misses(void)
{
    return s_facingMiss;
}

void rd_vu_facing_begin(void)
{
    s_facingBuild.count = 0;
    s_facingBuild.inStrip = 0;
    s_facingBuild.ok = true;
}

void rd_vu_facing_vertex(int stripFirst, const float *pos, const float *nrm)
{
    FacingBuild *b = &s_facingBuild;
    if (!b->ok) {
        return;
    }
    if (!pos || !nrm) {
        b->ok = false;
        return;
    }
    const uint32_t need = b->count / 8u + 1u;
    if (need > b->cap) {
        const uint32_t cap = need < 256u ? 256u : need * 2u;
        uint8_t *nb = realloc(b->bits, cap);
        if (!nb) {
            b->ok = false;
            return;
        }
        memset(nb + b->cap, 0, cap - b->cap);
        b->bits = nb;
        b->cap = cap;
    }
    b->inStrip = stripFirst ? 1u : b->inStrip + 1u;
    const uint32_t v = b->count++;
    if ((v & 7u) == 0u) {
        b->bits[v >> 3] = 0; /* a new byte: no earlier packet's bits past the count */
    }
    if (b->inStrip >= 3u && windingFlip(b->p[0], b->p[1], pos, b->n[0], b->n[1], nrm)) {
        b->bits[v >> 3] |= (uint8_t)(1u << (v & 7u));
    }
    memcpy(b->p[0], b->p[1], sizeof(b->p[0]));
    memcpy(b->n[0], b->n[1], sizeof(b->n[0]));
    memcpy(b->p[1], pos, sizeof(b->p[1]));
    memcpy(b->n[1], nrm, sizeof(b->n[1]));
}

int rd__vu_facing_bit(uint32_t v)
{
    const FacingBuild *b = &s_facingBuild;
    if (!b->ok || v >= b->count) {
        return -1;
    }
    return (b->bits[v >> 3] >> (v & 7u)) & 1;
}

static FacingEntry *facingSlot(uint64_t hash)
{
    if (!s_facingCap) {
        return NULL;
    }
    uint32_t i = (uint32_t)(hash ^ (hash >> 32)) & (s_facingCap - 1u);
    while (s_facing[i].hash != 0 && s_facing[i].hash != hash) {
        i = (i + 1u) & (s_facingCap - 1u);
    }
    return &s_facing[i];
}

static void facingClear(void)
{
    for (uint32_t i = 0; i < s_facingCap; i++) {
        free(s_facing[i].bits);
    }
    free(s_facing);
    s_facing = NULL;
    s_facingCap = s_facingUsed = 0;
    s_facingBytes = 0;
}

/* keeps the table being built under hash (nv vertices) */
static void facingKeep(uint64_t hash, uint32_t nv)
{
    const uint32_t bytes = (nv + 7u) / 8u;
    if (s_facingBytes + bytes > (32u << 20)) {
        rd__log("VU facing: the EE's tables passed 32 MiB (%u packets): emptied; meshes built "
                "again from older packets draw without side bands",
                s_facingUsed);
        facingClear();
        s_facingEmptied++;
    }
    if ((s_facingUsed + 1u) * 2u > s_facingCap) {
        const uint32_t cap = s_facingCap ? s_facingCap * 2u : 1024u;
        FacingEntry *old = s_facing;
        const uint32_t oldCap = s_facingCap;
        s_facing = calloc(cap, sizeof(FacingEntry));
        if (!s_facing) {
            s_facing = old;
            return;
        }
        s_facingCap = cap;
        for (uint32_t i = 0; i < oldCap; i++) {
            if (old[i].hash != 0) {
                *facingSlot(old[i].hash) = old[i];
            }
        }
        free(old);
    }
    FacingEntry *e = facingSlot(hash);
    if (!e) {
        return; /* no memory for the store */
    }
    const uint8_t *bits = s_facingBuild.bits;
    if (e->hash == hash) {
        if (!e->conflict && (e->count != nv || memcmp(e->bits, bits, bytes) != 0)) {
            e->conflict = true;
            s_facingConflicts++;
            if (s_facingConflicts <= 8u || s_facingConflicts % 100u == 0u) {
                rd__log("VU facing: mesh %016llx built from packets whose normals disagree (%u "
                        "so far): its draws have no side bands",
                        (unsigned long long)hash, s_facingConflicts);
            }
        }
        return;
    }
    uint8_t *copy = malloc(bytes ? bytes : 1u);
    if (!copy) {
        return;
    }
    memcpy(copy, bits, bytes);
    e->hash = hash;
    e->bits = copy;
    e->count = nv;
    e->conflict = false;
    s_facingUsed++;
    s_facingBytes += bytes;
    if (s_facingUsed == 1u) {
        rd__log("VU facing: the EE's tables (the p2o strip records' normals, every program): "
                "a triangle's front is the side its normals point to (ICO_VU_MARK_FLIP)");
    }
}

uint64_t rd_vu_facing_attach(RdVuMeshDesc *d)
{
    FacingBuild *b = &s_facingBuild;
    uint32_t nv = 0;
    const uint64_t hash = d ? rd_vu_mesh_desc_hash(d, &nv, NULL) : 0;
    if (d) {
        d->hash = hash; /* the stream hashed once (rd_mesh.h RdVuMeshDesc.hash) */
    }
    if (hash != 0 && b->count != 0) {
        if (b->ok && b->count == nv) {
            facingKeep(hash, nv);
        } else {
            s_facingVoid++;
            if (s_facingVoid <= 8u || s_facingVoid % 100u == 0u) {
                rd__log("VU facing: mesh %s (%016llx): no table (%s; %u so far): its draws "
                        "have no side bands unless its stream has normals",
                        d->debugName ? d->debugName : "?", (unsigned long long)hash,
                        b->ok ? "the strips wrote another vertex count"
                              : "a vertex without a normal",
                        s_facingVoid);
            }
        }
    }
    const bool built = b->count != 0;
    b->count = 0; /* used once */
    b->ok = true;
    const FacingEntry *e = hash != 0 ? facingSlot(hash) : NULL;
    if (e && e->hash == hash && !e->conflict && e->count == nv) {
        d->facing = e->bits;
        d->facingCount = nv;
    } else if (hash != 0 && !built && !d->facing && d->qwPerVertex == RD_VU_QW_PRELIT) {
        /* a prelit packet's mesh built again (Packet.c pac_HostMeshFor: its
         * id stale or evicted; a morph's rebuild) with no strip records
         * written and no table kept for this stream in this run: its draws
         * have no side bands (RD_VU_NOFACE_NO_TABLE, counted in the 10 s
         * line).  A conflict was logged when it was found. */
        const bool conflict = e && e->hash == hash && e->conflict;
        s_facingMiss++;
        if (!conflict && (s_facingMiss <= 8u || s_facingMiss % 100u == 0u)) {
            rd__log("VU facing: mesh %s (%016llx) built again without its strip records and no "
                    "table kept for its stream (%s; %u so far): its draws have no side bands "
                    "until the stage is loaded again",
                    d->debugName ? d->debugName : "?", (unsigned long long)hash,
                    e && e->hash == hash ? "the kept table has another vertex count"
                    : s_facingEmptied    ? "the store was emptied past 32 MiB, or a save state "
                                           "loaded into this run, or a morphed stream"
                                         : "a save state loaded into this run, or a morphed "
                                           "stream",
                    s_facingMiss);
        }
    }
    return hash;
}

uint64_t rd__mesh_join_part(RdMeshRec *const *ms, uint32_t n, uint64_t sig)
{
    bool fresh = false;
    for (uint32_t k = 0; k < n; k++) {
        fresh |= ms[k]->partJoinSig != sig;
    }
    if (!fresh) {
        return 0;
    }
    rd__mark_lock(); /* the game thread marks the meshes it makes, and counts marks */
    const bool changed = joinStrips(ms, n);
    rd__mark_unlock();
    for (uint32_t k = 0; k < n; k++) {
        ms[k]->partJoinSig = sig;
    }
    return changed ? 1u : 0u;
}

/* -------------------------------------------------------- the card test
 * The region rule's card test (vu_common.hlsli vu_strip_card, rd_mesh.h
 * RdVuCards): a triangle the rule would draw clipped in a state other than
 * out of the box is left out when it belongs to a card, a free-standing
 * strip none of whose triangles passes the region test.  The vertex
 * shaders used to walk the strip for every vertex (up to 1,024 transforms
 * and two scans of the stream, in loops); the CPU decides it here instead,
 * once per tick for each free-standing strip of a draw, with the shaders'
 * own test (vu1_ref.h vu1ref_strip_card: round to nearest, the shaders'
 * order of operations), and hands the verdicts over in the payload.  Most
 * strips pass at their first triangle, so the cost is about three vertex
 * transforms a strip (counted for the summary line, rd_vu_card_counts). */

static uint64_t s_cardStripsTested, s_cardTrisTested;
static double s_cardMs;
static uint8_t *s_cardBuf;
static size_t s_cardCap;

void rd_vu_card_counts(uint64_t *strips, uint64_t *triangles, double *ms)
{
    *strips = s_cardStripsTested;
    *triangles = s_cardTrisTested;
    *ms = s_cardMs;
}

/* m's free-standing strips (RdMeshRec.cardStrips: the runs between two
 * strip flags of a batch, ST.w < 1 on a strip's first vertex as
 * batchIndices reads it, three vertices or more, no triangle marked
 * ICO_VU_MARK_JOINED at creation; the part joining at replay, rd_join.c,
 * may mark more, which the shader's JOINED test then catches) and a
 * skinned mesh's bone qwords (boneQwUsed: vu_skin.hlsl vu_bone_mat's
 * clamped address of every weight, plus its four qwords).  The game writes
 * a weight's address as bone * 4 + 16 with bones 0..59 (Packet.c
 * pac_makeClusterStrip asserts below 60), so 16..252: bone 59, or an
 * address below 16 (a negative bone, which no model has), makes 240 and
 * leaves no room for the card bits (rd_replay_vu.c doVuDraw logs it once).
 * The 145 dumps on the maintainer's machine (4,875 skinned draws,
 * 2026-10-15) reach bones 0..58, never below 16 (rd_stream_audit reports
 * the range) */
static void cardStrips(RdMeshRec *m)
{
    const uint32_t qpv = m->qwPerVertex, nv = m->vertexCount;
    free(m->cardStrips);
    m->cardStrips = NULL;
    m->cardStripCount = 0;
    m->boneQwUsed = 0;
    if (!m->vu || nv < 3 ||
        (qpv != RD_VU_QW_PRELIT && qpv != RD_VU_QW_LIT && qpv != RD_VU_QW_SKIN)) {
        return;
    }
    if (qpv == RD_VU_QW_SKIN) {
        for (uint32_t v = 0; v < nv; v++) {
            const float *wt = m->stream[(size_t)v * qpv + 2];
            for (int j = 0; j < 4; j += 2) {
                uint32_t a;
                memcpy(&a, &wt[j], 4);
                a -= 16u;
                const uint32_t used = (a < 236u ? a : 236u) + 4u;
                m->boneQwUsed = used > m->boneQwUsed ? used : m->boneQwUsed;
            }
        }
    }
    uint8_t *joined = calloc(nv, 1);
    uint32_t *out = malloc(((size_t)nv / 3 + 1) * 2 * sizeof(uint32_t));
    if (!joined || !out) {
        free(joined);
        free(out);
        return;
    }
    const uint32_t *ix = m->index;
    for (uint32_t i = 0; i + 2 < m->indexCount; i += 3) {
        const uint32_t k = ix[i] >> 2;
        if ((rd__mesh_kick_mark(m, k) & ICO_VU_MARK_JOINED) != 0u && k < nv) {
            joined[k] = 1;
        }
    }
    const uint32_t stAt = qpv - 2;
    uint32_t n = 0;
    for (uint32_t b = 0; b < m->batchCount; b++) {
        const uint32_t fv = m->batches[b].firstVertex;
        if (fv >= nv) {
            continue;
        }
        const uint32_t ev =
            m->batches[b].vertexCount < nv - fv ? fv + m->batches[b].vertexCount : nv;
        uint32_t s = fv;
        for (uint32_t v = fv + 1; v <= ev; v++) {
            if (v < ev && !(m->stream[(size_t)v * qpv + stAt][3] < 1.0f)) {
                continue;
            }
            /* the strip s .. v - 1: its kicks are s + 2 .. v - 1 */
            bool free_ = v - s >= 3;
            for (uint32_t k = s + 2; free_ && k < v; k++) {
                free_ = !joined[k];
            }
            if (free_) {
                out[2 * n] = s;
                out[2 * n + 1] = v;
                n++;
            }
            s = v;
        }
    }
    free(joined);
    if (n == 0) {
        free(out);
        return;
    }
    m->cardStrips = out;
    m->cardStripCount = n;
}

/* The card section (rd_mesh.h RdVuCards) of the count strips at strips
 * (first vertex, one past the last, in order), whose vertices are qpv
 * qwords each from stream, at the camera of the VU memory mem (and the
 * bones of a cluster draw): in a buffer of this file's, *bytes long */
static const uint8_t *cardsMake(int kind, const float (*mem)[4], const float (*bones)[4],
                                const float (*stream)[4], uint32_t qpv, const uint32_t *strips,
                                uint32_t count, uint32_t *bytes)
{
    RdVuCards h;
    h.firstKick = strips[0];
    h.kickCount = strips[2 * count - 1] - strips[0];
    h.any = 0;
    h.words = ((h.kickCount + 15u) / 16u + 3u) & ~3u;
    const size_t need = sizeof(h) + (size_t)h.words * 4u;
    if (need > s_cardCap) {
        uint8_t *nb = realloc(s_cardBuf, need);
        if (!nb) {
            return NULL;
        }
        s_cardBuf = nb;
        s_cardCap = need;
    }
    memset(s_cardBuf, 0, need);
    uint32_t *w = (uint32_t *)(void *)(s_cardBuf + sizeof(h));
    /* the shaders' rounding (the simulation runs toward zero) */
    const int mode = fegetround();
    if (mode != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    const double t0 = rd__now_ms();
    uint32_t tested = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t s = strips[2 * i], e = strips[2 * i + 1];
        if (vu1ref_strip_card(kind, mem, bones, stream + (size_t)s * qpv, qpv, e - s, &tested)) {
            for (uint32_t v = s; v < e; v++) {
                const uint32_t k = v - h.firstKick;
                w[k >> 4] |= 3u << ((k & 15u) * 2u);
            }
            h.any = 3;
        }
    }
    s_cardMs += rd__now_ms() - t0;
    if (mode != FE_TONEAREST) {
        fesetround(mode);
    }
    s_cardStripsTested += count;
    s_cardTrisTested += tested;
    memcpy(s_cardBuf, &h, sizeof(h));
    *bytes = (uint32_t)need;
    return s_cardBuf;
}

/* The program's card test kind (vu1_ref.h VU1REF_CARD_*), -1 for a draw
 * without the region rule */
static int cardKind(uint8_t prog, uint8_t clip)
{
    if (clip != RD_VU_CLIP_REGION) {
        return -1;
    }
    switch (prog) {
    case RD_PROG_PRELIT:
    case RD_PROG_LIT:
    case RD_PROG_LIT_SPEC:
    case RD_PROG_REFLECT:
        return VU1REF_CARD_NORMAL;
    case RD_PROG_SKIN:
    case RD_PROG_SKIN_SPEC:
        return VU1REF_CARD_CLUSTER;
    case RD_PROG_GRID:
    case RD_PROG_GRID_LIT:
        return VU1REF_CARD_MESH;
    default:
        return -1;
    }
}

/* The card section of a mesh draw of batches first .. first + n - 1 of m
 * (none: NULL, when no free-standing strip lies in them) */
static const uint8_t *meshCards(const RdMeshRec *m, uint32_t first, uint32_t n, int kind,
                                const float (*mem)[4], const float (*bones)[4], uint32_t *bytes)
{
    if (kind < 0 || !m->cardStripCount || n == 0) {
        return NULL;
    }
    const uint32_t v0 = m->batches[first].firstVertex;
    const uint32_t v1 =
        m->batches[first + n - 1].firstVertex + m->batches[first + n - 1].vertexCount;
    /* the first strip from v0 (in order: a binary search) */
    uint32_t lo = 0, hi = m->cardStripCount;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (m->cardStrips[2 * mid] < v0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    uint32_t end = lo;
    while (end < m->cardStripCount && m->cardStrips[2 * end + 1] <= v1) {
        end++;
    }
    if (end == lo) {
        return NULL;
    }
    return cardsMake(kind, mem, bones, rd__mesh_game_stream(m), m->qwPerVertex,
                     m->cardStrips + 2 * lo, end - lo, bytes);
}

/* A grid of one strip (a grid of two or more is joined, rd_replay.c):
 * its stripLen vertices after the VIF qword, the tag and the colour */
static const uint8_t *gridCards(const float (*mem)[4], const float (*qw)[4], uint32_t qpv,
                                uint32_t stripLen, uint32_t *bytes)
{
    const uint32_t strip[2] = {0, stripLen};
    return cardsMake(VU1REF_CARD_MESH, mem, NULL, qw + 3, qpv, strip, 1, bytes);
}

uint32_t rd__vu_cards_at(const uint8_t *payload, uint32_t size, RdVuCards *cards)
{
    const uint64_t head = sizeof(RdVuPayload) + sizeof(RdVuBlock);
    if (!payload || size < head) {
        return 0;
    }
    RdVuPayload p;
    memcpy(&p, payload, sizeof(p));
    const uint64_t at = head + ((uint64_t)p.boneQw + p.streamQw) * 16u +
                        (uint64_t)p.materialCount * sizeof(RdMaterial);
    if (at + sizeof(RdVuCards) > size) {
        return 0;
    }
    memcpy(cards, payload + at, sizeof(*cards));
    if (cards->words > (size - at - sizeof(RdVuCards)) / 4u ||
        cards->kickCount > (uint64_t)cards->words * 16u) {
        return 0;
    }
    return (uint32_t)(at + sizeof(RdVuCards));
}

void rd__vu_cards_merge(uint8_t *out, uint32_t outSize, const uint8_t *prev, uint32_t prevSize)
{
    RdVuCards co, cp;
    const uint32_t wo = rd__vu_cards_at(out, outSize, &co);
    const uint32_t wp = rd__vu_cards_at(prev, prevSize, &cp);
    if (!wo || !wp || co.firstKick != cp.firstKick || co.kickCount != cp.kickCount ||
        co.words != cp.words) {
        return;
    }
    for (uint32_t i = 0; i < co.words; i++) {
        uint32_t o, q;
        memcpy(&o, out + wo + 4u * i, 4);
        memcpy(&q, prev + wp + 4u * i, 4);
        /* the tick before's own verdicts (its second bits) into the first */
        o = (o & 0xAAAAAAAAu) | ((q & 0xAAAAAAAAu) >> 1);
        memcpy(out + wo + 4u * i, &o, 4);
    }
    co.any = (co.any & 2u) | ((cp.any & 2u) >> 1);
    memcpy(out + wo - sizeof(co), &co, sizeof(co));
}

void rd__vu_cards_fill_frame(RdFrame *f)
{
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            RdCmd *c = &f->lists[l].cmds[i];
            if (c->type != RDC_MESH && c->type != RDC_SKINNED && c->type != RDC_GRID) {
                continue;
            }
            RdVuCards h;
            const uint8_t *pl = f->payload + c->u[1];
            if (c->u[2] < sizeof(RdVuPayload) + sizeof(RdVuBlock) ||
                rd__vu_cards_at(pl, c->u[2], &h)) {
                continue;
            }
            RdVuPayload p;
            memcpy(&p, pl, sizeof(p));
            const float (*mem)[4] = (const float (*)[4])(const void *)(pl + sizeof(RdVuPayload));
            const float (*after)[4] =
                (const float (*)[4])(const void *)(pl + sizeof(RdVuPayload) + sizeof(RdVuBlock));
            uint32_t bytes = 0;
            const uint8_t *cards = NULL;
            const int kind = cardKind(p.prog, p.clip);
            if (c->type == RDC_GRID) {
                if (p.batchCount == 1 && kind >= 0) {
                    cards = gridCards(mem, after, p.qwPerVertex, p.vertsPerBatch, &bytes);
                }
            } else {
                const RdMeshRec *m = rd__mesh_rec(c->u[0]);
                if (m && m->vu && p.firstBatch < m->batchCount && p.batchCount &&
                    p.firstBatch + p.batchCount <= m->batchCount &&
                    (kind != VU1REF_CARD_CLUSTER || p.boneQw >= 240u)) {
                    cards = meshCards(m, p.firstBatch, p.batchCount, kind, mem,
                                      kind == VU1REF_CARD_CLUSTER ? after : NULL, &bytes);
                }
            }
            if (!cards) {
                continue;
            }
            const uint32_t old = c->u[2];
            const uint32_t off = rd__frame_payload(f, NULL, old + bytes);
            memcpy(f->payload + off, f->payload + c->u[1], old);
            memcpy(f->payload + off + old, cards, bytes);
            c->u[1] = off;
            c->u[2] = old + bytes;
        }
    }
}

bool rd__vu_mesh_copy_marks(RdMeshRec *dst, const RdMeshRec *src)
{
    free(dst->kickMark);
    dst->kickMark = NULL;
    dst->markCount = 0;
    /* the facing marks' source with them (a copy without its source's
     * marks keeps its own: none on the failures below) */
    dst->facingFrom =
        src->kickMark && dst->indexCount != src->indexCount ? RD_MESH_FACING_NONE : src->facingFrom;
    dst->facingWhy = dst->facingFrom != RD_MESH_FACING_NONE   ? 0
                     : src->facingFrom != RD_MESH_FACING_NONE ? RD_VU_NOFACE_COPY
                                                              : src->facingWhy;
    if (!src->kickMark || dst->indexCount != src->indexCount) {
        return !src->kickMark;
    }
    dst->kickMark = malloc(src->markCount ? src->markCount : 1u);
    if (dst->kickMark) {
        memcpy(dst->kickMark, src->kickMark, src->markCount);
        dst->markCount = src->markCount;
    }
    return dst->kickMark != NULL;
}

/* the last stream serial handed out (RdMeshRec.streamSerial); a write of a
 * stream never overlaps a picture's reads (the hand-over, rd_thread.h), and
 * the count is atomic for the two threads that write streams */
static uint64_t s_streamSerial;

void rd__mesh_stream_written(RdMeshRec *m)
{
    if (m) {
        m->streamSerial = __atomic_add_fetch(&s_streamSerial, 1, __ATOMIC_RELAXED);
    }
}

/* rd__vu_mesh_create_raw's record, not live yet (meshLive): NULL on failure */
static RdMeshRec *meshMake(uint32_t *id, bool scratch, const float (*stream)[4],
                           uint32_t vertexCount, uint32_t qwPerVertex, const uint32_t *index,
                           uint32_t indexCount, const RdVuBatchRec *batches, uint32_t batchCount,
                           const char *name)
{
    if (!scratch && rd__game_side()) {
        rd__beside_or_wait();
    }
    RdMeshRec *m = meshAlloc(id, scratch);
    if (!m) {
        return NULL;
    }
    const size_t sq = (size_t)vertexCount * qwPerVertex;
    m->vu = 1;
    m->vertexCount = vertexCount;
    m->stripCount = batchCount;
    m->qwPerVertex = qwPerVertex;
    m->batchCount = batchCount;
    m->indexCount = indexCount;
    m->stream = malloc(sq ? sq * 16 : 16);
    m->index = malloc(indexCount ? (size_t)indexCount * 4 : 4);
    m->batches = calloc(batchCount ? batchCount : 1, sizeof(RdVuBatchRec));
    if (!m->stream || !m->index || !m->batches) {
        meshFree(m);
        return NULL;
    }
    if (sq) {
        memcpy(m->stream, stream, sq * 16);
    }
    if (indexCount) {
        memcpy(m->index, index, (size_t)indexCount * 4);
    }
    if (batchCount) {
        memcpy(m->batches, batches, (size_t)batchCount * sizeof(RdVuBatchRec));
    }
    snprintf(m->name, sizeof(m->name), "%s", name ? name : "vu mesh");
    rd__mark_lock(); /* the interpolation's scratch meshes and rd__mesh_join_part mark too */
    extendSheet(m);
    markLaterOverlaps(m);
    markContentHidden(m);
    markJoinedStrips(m);
    markWinding(m);
    cardStrips(m);
    rd__mark_unlock();
    rd__mesh_stream_written(m); /* the stream as created, a sheet's tiles with it */
    return m;
}

uint32_t rd__vu_mesh_create_raw(const float (*stream)[4], uint32_t vertexCount,
                                uint32_t qwPerVertex, const uint32_t *index, uint32_t indexCount,
                                const RdVuBatchRec *batches, uint32_t batchCount, const char *name)
{
    uint32_t id = 0;
    const RdMeshRec *m = meshMake(&id, false, stream, vertexCount, qwPerVertex, index, indexCount,
                                  batches, batchCount, name);
    if (!m) {
        return 0;
    }
    meshLive(id, m);
    return id;
}

uint32_t rd__vu_mesh_create_scratch(const float (*stream)[4], uint32_t vertexCount,
                                    uint32_t qwPerVertex, const uint32_t *index,
                                    uint32_t indexCount, const RdVuBatchRec *batches,
                                    uint32_t batchCount, const char *name)
{
    uint32_t id = 0;
    if (!meshMake(&id, true, stream, vertexCount, qwPerVertex, index, indexCount, batches,
                  batchCount, name)) {
        return 0;
    }
    meshLiveNow(&id); /* what the picture being made reads: its own thread's */
    return id;
}

static uint32_t tagWord(const float *q)
{
    uint32_t w;
    memcpy(&w, q, 4);
    return w;
}

static uint32_t tagPrim(const float *q)
{
    uint32_t hi;
    memcpy(&hi, (const char *)q + 4, 4);
    return (hi >> 15) & 0x7FF; /* bits 47..57 of the tag's first doubleword */
}

/* The walk of a desc (rd_create_vu_mesh, rd_vu_mesh_desc_hash): false for a
 * desc rd_create_vu_mesh refuses; *nv the vertex count of all batches (each
 * batch's GIF tag holds its NLOOP). */
static bool descCount(const RdVuMeshDesc *d, uint32_t *nv)
{
    *nv = 0;
    if (!d || !d->qw || d->qwPerVertex == 0 || d->batchCount == 0 || !d->batches) {
        return false;
    }
    uint64_t total = 0;
    for (uint32_t b = 0; b < d->batchCount; b++) {
        const uint32_t at = d->batches[b].firstQw;
        if (at >= d->qwCount) {
            return false;
        }
        const uint32_t n = tagWord(d->qw[at]) & 0x7FFF;
        if (at + 1 + (uint64_t)n * d->qwPerVertex > d->qwCount) {
            rd__log("rd_create_vu_mesh(%s): batch %u runs past the stream",
                    d->debugName ? d->debugName : "?", b);
            return false;
        }
        total += n;
    }
    if (total >= (1u << 30)) {
        return false;
    }
    *nv = (uint32_t)total;
    return true;
}

/* The bytes rd_mesh.h's mesh identity hashes, in one buffer: the header
 * ("ICOMESH1", qwPerVertex, batchCount, the batches' vertex counts), then
 * the tagless stream at *streamAt.  NULL on no memory; free() it. */
static uint8_t *taglessBuild(const RdVuMeshDesc *d, uint32_t nv, size_t *streamAt, size_t *bytes)
{
    const size_t hdr = 16 + (size_t)d->batchCount * 4;
    const size_t sb = (size_t)nv * d->qwPerVertex * 16;
    uint8_t *buf = malloc(hdr + (sb ? sb : 16));
    if (!buf) {
        return NULL;
    }
    memcpy(buf, "ICOMESH1", 8);
    memcpy(buf + 8, &d->qwPerVertex, 4);
    memcpy(buf + 12, &d->batchCount, 4);
    size_t at = hdr;
    for (uint32_t b = 0; b < d->batchCount; b++) {
        const uint32_t q = d->batches[b].firstQw;
        const uint32_t n = tagWord(d->qw[q]) & 0x7FFF;
        memcpy(buf + 16 + (size_t)b * 4, &n, 4);
        memcpy(buf + at, d->qw[q + 1], (size_t)n * d->qwPerVertex * 16);
        at += (size_t)n * d->qwPerVertex * 16;
    }
    *streamAt = hdr;
    *bytes = hdr + sb;
    return buf;
}

/* the first vertex's normal.w for the lit and skinned layouts */
static float streamNormalW(const float (*stream)[4], uint32_t nv, uint32_t qpv)
{
    return nv && qpv >= 4 ? stream[1][3] : 0.0f;
}

/* The static kicks of one batch (n vertices from v in the mesh numbering):
 * vertex k >= 2 kicks unless k or k-1 carries the strip flag (ST.w < 1; ST
 * is the second-last quadword of a vertex in normal_c, normal_l and
 * cluster).  Appends the indices at index, returns how many. */
static uint32_t batchIndices(const float (*stream)[4], uint32_t qpv, uint32_t v, uint32_t n,
                             uint32_t *index)
{
    const uint32_t stAt = qpv >= 3 ? qpv - 2 : 0;
    uint32_t ni = 0;
    for (uint32_t k = 2; k < n; k++) {
        const float *st0 = stream[(size_t)(v + k) * qpv + stAt];
        const float *st1 = stream[(size_t)(v + k - 1) * qpv + stAt];
        if (st0[3] < 1.0f || st1[3] < 1.0f) {
            continue; /* vertex k or k-1 starts a strip */
        }
        for (uint32_t c = 0; c < 3; c++) {
            index[ni++] = ICO_VU_INDEX(v + k, c);
        }
    }
    return ni;
}

uint64_t rd_vu_mesh_desc_hash(const RdVuMeshDesc *d, uint32_t *vertexCount, float *normalW)
{
    uint32_t nv = 0;
    uint64_t h = 0;
    float nw = 0.0f;
    size_t streamAt, bytes;
    uint8_t *buf;
    if (descCount(d, &nv) && (buf = taglessBuild(d, nv, &streamAt, &bytes)) != NULL) {
        h = xxh3_64(buf, bytes);
        nw = streamNormalW((const float (*)[4])(void *)(buf + streamAt), nv, d->qwPerVertex);
        free(buf);
    } else {
        nv = 0;
    }
    if (vertexCount) {
        *vertexCount = nv;
    }
    if (normalW) {
        *normalW = nw;
    }
    return h;
}

RdMesh rd_create_vu_mesh(const RdVuMeshDesc *d)
{
    uint32_t nv;
    if (!descCount(d, &nv)) {
        rd__ledger_build_failed(d ? d->debugName : NULL);
        return (RdMesh){0};
    }
    size_t streamAt, bytes;
    uint8_t *buf = taglessBuild(d, nv, &streamAt, &bytes);
    uint32_t *index = malloc((size_t)(nv ? nv : 1) * 3 * 4);
    RdVuBatchRec *br = calloc(d->batchCount, sizeof(RdVuBatchRec));
    if (!buf || !index || !br) {
        free(buf);
        free(index);
        free(br);
        rd__ledger_build_failed(d->debugName);
        return (RdMesh){0};
    }
    const float (*stream)[4] = (const float (*)[4])(void *)(buf + streamAt);
    uint32_t v = 0, ni = 0;
    for (uint32_t b = 0; b < d->batchCount; b++) {
        const uint32_t at = d->batches[b].firstQw;
        const uint32_t n = tagWord(d->qw[at]) & 0x7FFF;
        br[b].srcQw = at;
        br[b].prim = tagPrim(d->qw[at]);
        br[b].material = d->batches[b].material;
        br[b].group = d->batches[b].group;
        br[b].firstVertex = v;
        br[b].vertexCount = n;
        br[b].firstIndex = ni;
        ni += batchIndices(stream, d->qwPerVertex, v, n, index + ni);
        br[b].indexCount = ni - br[b].firstIndex;
        v += n;
    }
    uint32_t id = 0;
    RdMeshRec *m = meshMake(&id, false, stream, nv, d->qwPerVertex, index, ni, br, d->batchCount,
                            d->debugName);
    if (m) {
        m->materialCount = d->materialCount;
        m->srcQw = d->qwCount;
        /* the caller's hash of this desc (rd_vu_facing_attach) or ours */
        m->hash = d->hash ? d->hash : xxh3_64(buf, bytes);
        if (d->facing) {
            /* the EE's facing table (Packet.c): the marks of every program */
            (void)rd__mesh_set_facing(m, d->facing, d->facingCount);
        }
        rd__ledger_built(d->debugName, m->indexCount ? m->indexCount / 3u : m->vertexCount);
        meshLive(id, m);
    } else {
        id = 0;
        rd__ledger_build_failed(d->debugName);
    }
    free(buf);
    free(index);
    free(br);
    return (RdMesh){id};
}

RdMesh rd_create_vu_mesh_replacement(const RdVuMeshDesc *orig, const RdVuReplacement *rep,
                                     const char *name)
{
    uint32_t onv;
    if (!rep || !descCount(orig, &onv) || rep->qwPerVertex != orig->qwPerVertex ||
        rep->batchCount > orig->batchCount || (rep->batchCount && !rep->batches) ||
        (rep->vertexCount && !rep->qw)) {
        return (RdMesh){0};
    }
    const uint32_t qpv = orig->qwPerVertex;
    uint64_t total = 0;
    for (uint32_t b = 0; b < rep->batchCount; b++) {
        const RdVuReplacementBatch *rb = &rep->batches[b];
        if ((uint64_t)rb->firstVertex + rb->vertexCount > rep->vertexCount) {
            return (RdMesh){0};
        }
        total += rb->vertexCount;
    }
    if (total >= (1u << 30)) {
        return (RdMesh){0};
    }
    const uint64_t hash = orig->hash ? orig->hash : rd_vu_mesh_desc_hash(orig, NULL, NULL);
    const uint32_t nv = (uint32_t)total;
    float (*stream)[4] = malloc((size_t)(nv ? nv : 1) * qpv * 16);
    uint32_t *index = malloc((size_t)(nv ? nv : 1) * 3 * 4);
    RdVuBatchRec *br = calloc(orig->batchCount, sizeof(RdVuBatchRec));
    if (!stream || !index || !br) {
        free(stream);
        free(index);
        free(br);
        return (RdMesh){0};
    }
    uint32_t v = 0, ni = 0;
    for (uint32_t b = 0; b < orig->batchCount; b++) {
        const uint32_t at = orig->batches[b].firstQw;
        const uint32_t n = b < rep->batchCount ? rep->batches[b].vertexCount : 0;
        br[b].srcQw = at;
        br[b].prim = tagPrim(orig->qw[at]);
        br[b].material = orig->batches[b].material;
        br[b].group = orig->batches[b].group;
        br[b].firstVertex = v;
        br[b].vertexCount = n;
        br[b].firstIndex = ni;
        if (n) {
            memcpy(stream[(size_t)v * qpv], rep->qw[(size_t)rep->batches[b].firstVertex * qpv],
                   (size_t)n * qpv * 16);
            ni += batchIndices((const float (*)[4])stream, qpv, v, n, index + ni);
        }
        br[b].indexCount = ni - br[b].firstIndex;
        v += n;
    }
    uint32_t id = 0;
    RdMeshRec *m = meshMake(&id, false, (const float (*)[4])stream, nv, qpv, index, ni, br,
                            orig->batchCount, name ? name : orig->debugName);
    if (!m) {
        id = 0;
    } else {
        m->materialCount = orig->materialCount;
        m->srcQw = orig->qwCount;
        m->hash = hash;
        m->replaced = 1;
        if (m->facingFrom == RD_MESH_FACING_NONE) {
            /* a prelit replacement: no normals, and the EE's table is the
             * original's (another vertex count): no side bands, counted */
            m->facingWhy = RD_VU_NOFACE_REPLACED;
        }
        meshLive(id, m);
    }
    free(stream);
    free(index);
    free(br);
    return (RdMesh){id};
}

/* A rewrite while frame `rec` records.  The presenter draws the two
 * frames closed last (rd_interp.c) after the game has recorded the next
 * one, so a stream either of them drew is kept before it is overwritten:
 * a morphing part (reg_setShape) then shows the shape of the tick it
 * belongs to, blended, instead of the newer tick's.  The game's own double
 * buffer (grp->packets and grp->morph in alternate frames) gives each frame
 * its own mesh; a mesh rewritten every frame keeps two versions.  lastUsed:
 * the last frame that drew it when the game rewrote it. */
static void keepVersion(RdMeshRec *m, uint32_t rec, uint32_t lastUsed)
{
    if (rd_interpolation_active() && lastUsed >= m->verFrame && lastUsed < rec &&
        lastUsed + 2 >= rec) {
        const int k = m->hist[0].to <= m->hist[1].to ? 0 : 1;
        const size_t size = (size_t)m->vertexCount * m->qwPerVertex * 16;
        if (!m->hist[k].stream) {
            m->hist[k].stream = malloc(size ? size : 16);
        }
        if (m->hist[k].stream) {
            if (size) {
                memcpy(m->hist[k].stream, m->stream, size);
            }
            m->hist[k].from = m->verFrame;
            m->hist[k].to = rec;
        }
    }
    m->verFrame = rec;
}

const float (*rd__mesh_stream_at(const RdMeshRec *m, uint32_t frame))[4]
{
    if (!m) {
        return NULL;
    }
    if (frame >= m->verFrame) {
        return (const float (*)[4])m->stream;
    }
    for (int k = 0; k < 2; k++) {
        if (m->hist[k].stream && m->hist[k].from <= frame && frame < m->hist[k].to) {
            return (const float (*)[4])m->hist[k].stream;
        }
    }
    return NULL;
}

/* the frame a rewrite made now belongs to */
static uint32_t rewriteFrame(void)
{
    return rd__rec_frame() ? g_rd.frameCounter : g_rd.frameCounter + 1;
}

/* The stream of m, mem (its content already in it), takes a packet's
 * vertices, and a sheet's tiles are made from them */
static void streamWrite(const RdMeshRec *m, float (*mem)[4], const float (*qw)[4])
{
    for (uint32_t b = 0; b < m->batchCount; b++) {
        const RdVuBatchRec *br = &m->batches[b];
        /* a sheet's batch: the packet holds its own vertices, not the tiles */
        const uint32_t n = m->tiledFrom ? m->tiledFrom - br->firstVertex : br->vertexCount;
        memcpy(mem[(size_t)br->firstVertex * m->qwPerVertex], qw[br->srcQw + 1],
               (size_t)n * m->qwPerVertex * 16);
    }
    if (m->tiledFrom) {
        retileSheet(m, mem);
    }
}

/* A rewrite kept while a picture's reads were open (rd_beside.h): the whole
 * stream as the packet makes it, built at the call, takes the place of the
 * record's before the next hand-over */
typedef struct Rewrite {
    uint32_t mesh, rec, lastUsed;
    float (*stream)[4];
} Rewrite;

static void streamChanged(RdMeshRec *m, bool changed)
{
    if (changed) {
        rd__hold_mesh_written(); /* the paused scene's key reads the morph */
    }
    rd__mesh_stream_written(m);
    m->replaySeen = 0; /* upload again at the next replay */
    m->gpuDirty = 1;   /* the device copy too */
}

static void rewriteNow(void *data)
{
    const Rewrite *k = data;
    RdMeshRec *m = rd__mesh_rec(k->mesh);
    if (!m) {
        free(k->stream);
        return;
    }
    if (m->next == k->stream) {
        m->next = NULL;
    }
    keepVersion(m, k->rec, k->lastUsed);
    const bool changed =
        memcmp(m->stream, k->stream, (size_t)m->vertexCount * m->qwPerVertex * 16) != 0;
    free(m->stream);
    m->stream = k->stream;
    streamChanged(m, changed);
}

/* false: the caller writes the stream itself, nothing reading it */
static bool rewriteKept(RdMeshRec *m, uint32_t id, const float (*qw)[4])
{
    if (!rd__beside_would()) {
        return false;
    }
    const uint32_t rec = rewriteFrame();
    if (m->next && m->nextRec == rec) {
        streamWrite(m, m->next, qw); /* rewritten again in the same frame */
        return true;
    }
    const size_t size = (size_t)m->vertexCount * m->qwPerVertex * 16;
    float (*mem)[4] = malloc(size ? size : 16);
    if (!mem) {
        return false;
    }
    if (size) {
        memcpy(mem, rd__mesh_game_stream(m), size);
    }
    streamWrite(m, mem, qw);
    Rewrite *k = rd__beside(rewriteNow, sizeof(*k), size, true);
    if (!k) {
        free(mem);
        return false;
    }
    *k = (Rewrite){id, rec, m->lastUsed, mem};
    m->next = mem;
    m->nextRec = rec;
    return true;
}

bool rd__mesh_update_kept(uint32_t id)
{
    const RdMeshRec *m = rd__mesh_rec(id);
    return m && m->next != NULL;
}

static void meshRewrite(RdMeshRec *m, const float (*qw)[4]);

/* mesh id's record when a packet may rewrite it; NULL for one gone, and for
 * a replaced mesh, whose stream is not the packet's layout */
static RdMeshRec *rewritable(uint32_t id)
{
    RdMeshRec *m = rd__mesh_rec(id);
    return m && m->vu && !m->replaced ? m : NULL;
}

bool rd_update_vu_mesh(RdMesh mesh, const float (*qw)[4])
{
    (void)rd__texlock_first();
    RdMeshRec *m = rewritable(mesh.id);
    if (!qw || !m) {
        return false;
    }
    rd__picture_go(); /* one kept back reads the mesh as it was: it goes first */
    if (rewriteKept(m, mesh.id, qw)) {
        return true;
    }
    rd__texlock_wait();
    m = rewritable(mesh.id); /* as it is after the wait */
    if (!m) {
        return false;
    }
    meshRewrite(m, qw);
    return true;
}

static void meshRewrite(RdMeshRec *m, const float (*qw)[4])
{
    keepVersion(m, rewriteFrame(), m->lastUsed);
    bool changed = false; /* other bytes than the stream holds (rd_hold.h) */
    for (uint32_t b = 0; b < m->batchCount; b++) {
        const RdVuBatchRec *br = &m->batches[b];
        /* a sheet's batch: the packet holds its own vertices, not the tiles */
        const uint32_t n = m->tiledFrom ? m->tiledFrom - br->firstVertex : br->vertexCount;
        changed = changed || memcmp(m->stream[(size_t)br->firstVertex * m->qwPerVertex],
                                    qw[br->srcQw + 1], (size_t)n * m->qwPerVertex * 16) != 0;
    }
    streamWrite(m, m->stream, qw);
    streamChanged(m, changed);
}

static void freeLater(void *data)
{
    meshFree(&g_rd.meshes[*(const uint32_t *)data]); /* taken again by nobody: gone, and live */
}

/* m freed, or gone for the game thread until its reads end (rd_beside.h) */
static void meshGo(RdMeshRec *m)
{
    uint32_t *op = rd__beside(freeLater, sizeof(uint32_t), 0, true);
    if (op) {
        *op = (uint32_t)(m - g_rd.meshes);
        m->gone = 1;
    } else {
        meshFree(m);
    }
}

void rd_destroy_vu_mesh(RdMesh mesh)
{
    RdMeshRec *m = rd__mesh_rec(mesh.id);
    if (m) {
        meshGo(m);
    }
}

bool rd_vu_mesh_valid(RdMesh mesh)
{
    RdMeshRec *m = rd__mesh_rec(mesh.id);
    return m && m->vu && !m->stale;
}

uint64_t rd_vu_mesh_hash(RdMesh mesh)
{
    RdMeshRec *m = rd__mesh_rec(mesh.id);
    return m && m->vu ? m->hash : 0;
}

bool rd_vu_mesh_replaced(RdMesh mesh)
{
    RdMeshRec *m = rd__mesh_rec(mesh.id);
    return m && m->vu && m->replaced;
}

void rd_vu_mesh_retire(bool (*pred)(uint64_t hash, bool replaced, void *user), void *user)
{
    rd__beside_or_wait(); /* the marks are the game thread's own */
    if (!g_rd.meshes) {
        return;
    }
    for (uint32_t i = 0; i < RD_MAX_MESHES; i++) {
        RdMeshRec *m = &g_rd.meshes[i];
        if ((!m->live && !m->mine) || m->gone || !m->vu || m->stale || m->transient) {
            continue;
        }
        if (!pred || pred(m->hash, m->replaced != 0, user)) {
            m->stale = 1;
            s_staleCount++;
        }
    }
}

/* The mesh id fields (rd_mesh.h rd_vu_mesh_note_field): an open-addressed
   table keyed by the field's address, the latest id per field.  Packets
   number in the thousands in a stage; the table doubles from 4096 up to
   1M fields. */
typedef struct MeshField {
    uintptr_t at; /* 0: empty */
    uint32_t id;
} MeshField;

static MeshField *s_fields;
static size_t s_fieldCap, s_fieldCount;
static int s_fieldsFull;

#define FIELD_CAP_MIN 4096u
#define FIELD_CAP_MAX (1u << 20)

static size_t fieldSlot(const MeshField *t, size_t cap, uintptr_t at)
{
    size_t i = (size_t)((at >> 2) * 0x9E3779B97F4A7C15ull) & (cap - 1);
    while (t[i].at != 0 && t[i].at != at) {
        i = (i + 1) & (cap - 1);
    }
    return i;
}

static int fieldsGrow(void)
{
    const size_t cap = s_fieldCap ? s_fieldCap * 2 : FIELD_CAP_MIN;
    MeshField *t;
    if (cap > FIELD_CAP_MAX || (t = (MeshField *)calloc(cap, sizeof *t)) == NULL) {
        return 0;
    }
    for (size_t i = 0; i < s_fieldCap; i++) {
        if (s_fields[i].at != 0) {
            t[fieldSlot(t, cap, s_fields[i].at)] = s_fields[i];
        }
    }
    free(s_fields);
    s_fields = t;
    s_fieldCap = cap;
    return 1;
}

void rd_vu_mesh_note_field(void *field, uint32_t id)
{
    const uintptr_t at = (uintptr_t)field;
    if (field == NULL || s_fieldsFull) {
        return;
    }
    /* at most half full */
    if ((s_fieldCount + 1) * 2 > s_fieldCap && !fieldsGrow()) {
        s_fieldsFull = 1;
        fprintf(stderr,
                "rd: the mesh id fields' table is full (%zu fields); a save state's hash "
                "counts the ones after it\n",
                s_fieldCount);
        return;
    }
    size_t i = fieldSlot(s_fields, s_fieldCap, at);
    if (s_fields[i].at == 0) {
        s_fields[i].at = at;
        s_fieldCount++;
    }
    s_fields[i].id = id;
}

size_t rd_vu_mesh_each_field(const void *lo, const void *hi,
                             void (*fn)(const void *field, void *user), void *user)
{
    size_t n = 0;
    for (size_t i = 0; i < s_fieldCap; i++) {
        uint32_t now;
        if (s_fields[i].at == 0 || s_fields[i].at < (uintptr_t)lo ||
            s_fields[i].at + sizeof now > (uintptr_t)hi) {
            continue;
        }
        memcpy(&now, (const void *)s_fields[i].at, sizeof now);
        if (now == s_fields[i].id) {
            fn((const void *)s_fields[i].at, user);
            n++;
        }
    }
    return n;
}

uint32_t rd_vu_mesh_gen_high(void)
{
    uint32_t high = s_genFloor;
    for (uint32_t i = 0; g_rd.meshes && i < RD_MAX_MESHES; i++) {
        if (g_rd.meshes[i].gen > high) {
            high = g_rd.meshes[i].gen;
        }
    }
    return high;
}

void rd_drop_vu_meshes(uint32_t savedGenHigh)
{
    rd__texlock_wait();
    /* the exact load's renderer half (its one caller, game/state_host.c):
       the occlusion test's verdicts are measured again (rd_occ_pay.h) */
    rd__occ_pay_forget("a save state was loaded");
    rd__ppj_jump(); /* no trial of the pre-pass across it (rd_pp_judge.h) */
    rd__zcj_jump(); /* nor of the zero cut's sprite check (rd_zc_judge.h) */
    const uint32_t high = rd_vu_mesh_gen_high();
    rd_vu_mesh_retire(NULL, NULL);
    s_genFloor = (savedGenHigh > high ? savedGenHigh : high) & 0xFFFF;
    /* the floor once per slot: a free one's generation now, a live one's
     * when it is next taken (meshAlloc) */
    for (uint32_t i = 0; g_rd.meshes && i < RD_MAX_MESHES; i++) {
        RdMeshRec *m = &g_rd.meshes[i];
        if (!m->live) {
            m->gen = m->gen > s_genFloor ? m->gen : s_genFloor;
        } else {
            s_floorPending[i >> 3] |= (uint8_t)(1u << (i & 7));
        }
    }
}

void rd__vu_mesh_sweep_stale(void)
{
    (void)rd__texlock_first();
    if (s_staleCount == 0 || !g_rd.meshes) {
        return;
    }
    rd__beside_or_wait();
    for (uint32_t i = 0; i < RD_MAX_MESHES && s_staleCount; i++) {
        RdMeshRec *m = &g_rd.meshes[i];
        /* the frame recording now and the two retained ones are younger */
        if (m->live && !m->gone && m->stale && m->lastUsed + 3 < g_rd.frameCounter) {
            meshGo(m);
        }
    }
}

void rd__mesh_shutdown(void)
{
    if (!g_rd.meshes) {
        return;
    }
    for (uint32_t i = 0; i < RD_MESH_SLOTS; i++) {
        if (g_rd.meshes[i].live) {
            meshFree(&g_rd.meshes[i]);
        }
        if (g_rd.meshes[i].gen > s_genFloor) {
            s_genFloor = g_rd.meshes[i].gen;
        }
    }
    /* the next rd_init's slots start at 0: the floor rule for a first use */
    memset(s_floorPending, 0, sizeof(s_floorPending));
    s_staleCount = 0;
}

/* ------------------------------------------------------------ VU images */

/* VIF UNPACKs write the input buffer at TOP; one staging area per list is
 * enough because every MSCAL reads what the UNPACKs just before it wrote
 * (the double-buffered TOPS alternate, the data does not mix). */
typedef struct RdVuList {
    Vu1Ref ref;
    int program;    /* resident program id, 0 = none uploaded yet */
    int code;       /* the last BEGIN code */
    int endTagHit;  /* a particle batch of this list would have clobbered mem[0..1] */
    uint8_t scroll; /* RD_VU_SCROLL_* of the last SET_UVOFFSET */
} RdVuList;

static RdVuList *s_vu;

static Vu1Ref s_scratch;

/* The programs the running disc's VU1 runs (vu1_ref.h VU1_VARIANT_*): the June
 * 2001 demo has its own cluster, mesh, normal_c and normal_l.  Read from
 * ico_region each time the lists are set up, since a replay selects the dump's
 * region after the renderer starts; says so once a run. */
static void vuSyncVariant(void)
{
    const int variant = ico_region == ICO_REGION_JUN26 ? VU1_VARIANT_JUN26 : VU1_VARIANT_PAL;
    for (int l = 0; s_vu && l < RD_LIST_COUNT; l++) {
        vu1ref_set_variant(&s_vu[l].ref, variant);
    }
    vu1ref_set_variant(&s_scratch, variant);
    static bool logged; /* once a run (rd__log_once's flags are full) */
    if (variant == VU1_VARIANT_JUN26 && !logged) {
        logged = true;
        rd__log("vu1: the June 2001 demo's programs (variant %s): %d semantic difference%s from "
                "the retail ones, listed in tools/test/vu1/jun26_vs_pal.md",
                vu1_variant_name(variant), VU1_JUN26_SEMANTIC_DIFFS,
                VU1_JUN26_SEMANTIC_DIFFS == 1 ? "" : "s");
    }
}

void rd__vu_init(void)
{
    free(s_vu);
    s_vu = calloc(RD_LIST_COUNT, sizeof(RdVuList));
    for (int l = 0; s_vu && l < RD_LIST_COUNT; l++) {
        vu1ref_init(&s_vu[l].ref);
    }
    vuSyncVariant();
}

void rd__vu_shutdown(void)
{
    free(s_vu);
    s_vu = NULL;
}

void *rd__vu_take(void)
{
    RdVuList *v = s_vu;
    s_vu = NULL;
    return v;
}

void rd__vu_give(void *lists)
{
    if (lists != NULL) {
        free(s_vu);
        s_vu = lists;
    }
}

static RdVuList *curVu(void)
{
    int l = rd_current_list();
    return s_vu && l >= 0 && l < RD_LIST_COUNT ? &s_vu[l] : NULL;
}

void rd__vu_load_common(const RdVuCommon *block)
{
    float qw[16][4];
    _Static_assert(sizeof(RdVuCommon) == sizeof(qw), "RdVuCommon is 16 quadwords");
    memcpy(qw, block, sizeof(qw));
    for (int l = 0; s_vu && l < RD_LIST_COUNT; l++) {
        vu1ref_load_common(&s_vu[l].ref, (const float (*)[4])qw);
        s_vu[l].endTagHit = 0;
        s_vu[l].scroll = 0;
    }
    vuSyncVariant();
}

void rd_vu_program(int id)
{
    RdVuList *v = curVu();
    if (v) {
        v->program = id;
    }
}

int rd_vu_current_program(void)
{
    RdVuList *v = curVu();
    return v ? v->program : 0;
}

void rd_vu_call(int code, const float (*top)[4], uint32_t qw)
{
    RdVuList *v = curVu();
    if (!v) {
        return;
    }
    /* the SET_* routines read fixed counts from TOP; a short unpack reads
     * whatever the buffer held before (zeros here) */
    static float buf[256][4];
    memset(buf, 0, sizeof(buf));
    if (top && qw) {
        memcpy(buf, top, (size_t)(qw > 256 ? 256 : qw) * 16);
    }
    const float (*in)[4] = (const float (*)[4])buf;
    Vu1Ref *r = &v->ref;
    switch (code) {
    case 2: { /* SET_UVOFFSET, every program (vu1_common.h:57) */
        vu1ref_set_uv_offset(r, in[0]);
        uint32_t zw[2];
        memcpy(zw, &in[0][2], sizeof(zw));
        v->scroll =
            (uint8_t)((zw[0] ? RD_VU_SCROLL_SINE_U : 0u) | (zw[1] ? RD_VU_SCROLL_SINE_V : 0u));
        return;
    }
    case 16:
        switch (v->program) {
        case 1:
        case 2:
            vu1ref_normal_set_matrix(r, in);
            return;
        case 3: {
            /* qw[0].x is the packet's copy count: at most the qwords after
             * qw[0] that buf holds (vu1ref_cluster_set_matrix reads qw[1..n]) */
            int32_t n;
            memcpy(&n, buf[0], sizeof n);
            if (n > 255) {
                n = 255;
                memcpy(buf[0], &n, sizeof n);
            }
            vu1ref_cluster_set_matrix(r, in);
            return;
        }
        case 4:
            vu1ref_mesh_set_matrix(r, in);
            return;
        case 5:
            vu1ref_particle_set_matrix(r, in);
            v->code = 18; /* falls through into BEGIN_PARTICLE (particle.vsm:43-61) */
            return;
        default:
            break;
        }
        break;
    case 18:
        switch (v->program) {
        case 1:
        case 2:
            vu1ref_normal_set_light(r, in);
            return;
        case 3:
            vu1ref_cluster_set_light(r, in);
            return;
        case 4:
            vu1ref_mesh_set_light(r, in);
            return;
        case 5:
            v->code = 18; /* BEGIN_PARTICLE */
            return;
        default:
            break;
        }
        break;
    case 20:
    case 22:
    case 24:
    case 32:
    case 34:
    case 36:
    case 38:
        v->code = code; /* a BEGIN entry: the batches that follow run its START loop */
        return;
    default:
        break;
    }
    rd__log_once(RD_ONCE_VU_CODE, "MSCAL code %d with program %d in list %d is not modelled", code,
                 v->program, rd_current_list());
}

/* ----------------------------------------------------------- the table */

typedef struct VuRow {
    uint8_t program, code, prog, vs, clip;
} VuRow;

static const VuRow kRows[] = {
    {1, 32, RD_PROG_PRELIT, RD_VS_VU_PRELIT, RD_VU_CLIP_REGION},
    {1, 34, RD_PROG_PRELIT, RD_VS_VU_PRELIT, RD_VU_CLIP_NONE},
    {1, 36, RD_PROG_PRELIT, RD_VS_VU_PRELIT, RD_VU_CLIP_SCISSOR},
    {2, 32, RD_PROG_LIT, RD_VS_VU_LIT, RD_VU_CLIP_REGION},
    {2, 34, RD_PROG_LIT_SPEC, RD_VS_VU_LIT_SPEC, RD_VU_CLIP_REGION},
    {2, 36, RD_PROG_LIT, RD_VS_VU_LIT, RD_VU_CLIP_SCISSOR},
    {2, 38, RD_PROG_REFLECT, RD_VS_VU_REFLECT, RD_VU_CLIP_REGION},
    {3, 20, RD_PROG_SKIN, RD_VS_VU_SKIN, RD_VU_CLIP_REGION},
    {3, 22, RD_PROG_SKIN_SPEC, RD_VS_VU_SKIN_SPEC, RD_VU_CLIP_REGION},
    {3, 24, RD_PROG_SKIN_SPEC, RD_VS_VU_SKIN_DEBUG, RD_VU_CLIP_REGION},
    {4, 20, RD_PROG_GRID, RD_VS_VU_GRID, RD_VU_CLIP_REGION},
    {4, 22, RD_PROG_GRID_LIT, RD_VS_VU_GRID_LIT, RD_VU_CLIP_REGION},
    {4, 24, RD_PROG_GRID_LIT, RD_VS_VU_GRID_SPEC, RD_VU_CLIP_REGION},
    {5, 18, RD_PROG_PARTICLE, RD_VS_VU_PARTICLE, RD_VU_CLIP_REGION},
};

bool rd__vu_row(int program, int code, uint8_t *prog, uint8_t *vs, uint8_t *clip)
{
    for (size_t i = 0; i < sizeof(kRows) / sizeof(kRows[0]); i++) {
        if (kRows[i].program == program && kRows[i].code == code) {
            *prog = kRows[i].prog;
            *vs = kRows[i].vs;
            *clip = kRows[i].clip;
            return true;
        }
    }
    return false;
}

/* The VuCB image a program reads (vu_common.hlsli's slot map): normal_c and
 * normal_l read memory 0..35; cluster, mesh and particle keep their SET_*
 * uploads in VF registers, which go to the slots the normal programs use. */
static void vuImage(const RdVuList *v, RdVuBlock *out)
{
    const Vu1Ref *r = &v->ref;
    memset(out, 0, sizeof(*out));
    switch (v->program) {
    case 1:
    case 2:
        memcpy(out->mem, r->mem, 36 * 16);
        break;
    case 3:
        memcpy(out->mem, r->mem, 16 * 16);
        memcpy(out->mem[28], r->vf[13], 8 * 16);
        break;
    case 4:
        memcpy(out->mem, r->mem, 16 * 16);
        memcpy(out->mem[16], r->vf[1], 4 * 16);
        memcpy(out->mem[28], r->vf[5], 8 * 16);
        break;
    default:
        memcpy(out->mem, r->mem, 16 * 16);
        memcpy(out->mem[16], r->vf[1], 8 * 16);
        break;
    }
}

bool rd_vu_draw_from_state(RdVuDraw *d)
{
    RdVuList *v = curVu();
    if (!d || !v) {
        return false;
    }
    uint8_t prog, vs, clip;
    if (!rd__vu_row(v->program, v->code, &prog, &vs, &clip)) {
        rd__log_once(RD_ONCE_VU_ROW,
                     "no table row for program %d code %d (list %d): the batch is not drawn",
                     v->program, v->code, rd_current_list());
        return false;
    }
    memset(d, 0, sizeof(*d));
    d->prog = (RdProg)prog;
    d->code = (uint8_t)v->code;
    d->clip = clip;
    d->scroll = v->scroll;
    vuImage(v, &d->vu);
    if (v->program == 3) {
        d->bones = (const float (*)[4])v->ref.mem[16];
        d->boneQw = 240; /* VU memory 16..255, VuBoneCB */
        if (v->endTagHit) {
            rd__log_once(RD_ONCE_VU_ENDTAG,
                         "particle end-tag quirk: a culled particle batch earlier in list %d "
                         "would have hidden this skinned draw on the PS2 (not reproduced)",
                         rd_current_list());
        }
    }
    return true;
}

/* --------------------------------------------------------------- draws */

static RdCmd *pushVu(uint8_t type, RdKey key, const RdVuPayload *p, const RdVuBlock *vu,
                     const void *bones, const void *stream, const RdMaterial *mats,
                     const uint8_t *cards, uint32_t cardBytes)
{
    RdFrame *f = rd__rec_frame();
    if (!f) {
        rd__push(type); /* reports once */
        return NULL;
    }
    const uint32_t sizes[6] = {(uint32_t)sizeof(*p),
                               (uint32_t)sizeof(*vu),
                               p->boneQw * 16u,
                               p->streamQw * 16u,
                               p->materialCount * (uint32_t)sizeof(RdMaterial),
                               cards ? cardBytes : 0u};
    const void *parts[6] = {p, vu, bones, stream, mats, cards};
    uint32_t total = 0;
    for (int i = 0; i < 6; i++) {
        total += sizes[i];
    }
    const uint32_t off = rd__frame_payload(f, NULL, total);
    uint32_t at = off;
    for (int i = 0; i < 6; i++) {
        if (parts[i] && sizes[i]) {
            memcpy(f->payload + at, parts[i], sizes[i]);
        }
        at += sizes[i];
    }
    /* the camera the draw is recorded under: a reflection camera's picture
     * (rd.h RdCamera.pictureW/H; rd_push_camera's scope), 0 under the
     * frame's camera */
    const int l = rd_current_list();
    const RdCamera *cam =
        l >= 0 && l < RD_LIST_COUNT ? rd__camera_at(f, l, f->lists[l].count) : NULL;
    RdCmd *c = rd__push(type);
    c->b[0] = p->prog;
    c->b[1] = p->code;
    c->b[2] = p->clip;
    /* b[3], b[6]: the camera's picture, half-width and half-height in GS
     * pixels, 0 for the full screen's (and in older dumps); rd_replay.c
     * puts it in FrameCB (vu_common.hlsli vu_picture_half) */
    c->b[3] = cam ? cam->pictureW : 0;
    c->b[6] = cam ? cam->pictureH : 0;
    c->u[1] = off;
    c->u[2] = total;
    c->keyLo = (uint32_t)key;
    c->keyHi = (uint32_t)(key >> 32);
    rd__stats_here()->draws++;
    return c;
}

void rd_draw_vu_mesh(RdMesh mesh, const RdVuDraw *d, RdKey key)
{
    const bool waited = rd__texlock_first();
    RdMeshRec *m = rd__mesh_rec(mesh.id);
    /* under Original a draw reads the record's shape and, for the card verdicts, its
     * stream, which this thread alone writes, so it is recorded beside a
     * picture's walk; so at every frame rate where changes are kept beside
     * the reads (rd_beside.h: a rewrite's stream is read from there, and the
     * marks counted under their lock).  Under ICO_RD_DECOUPLE=0 the first
     * draw of a range, which counts the triangles' marks, waits, the walk
     * adding to them (rd_join.c) */
    if (!waited && !rd__beside_on() &&
        (!m || !d ||
         !rd__ledger_draw_known(mesh.id, d->firstBatch,
                                d->batchCount == 0 || d->firstBatch + d->batchCount > m->batchCount
                                    ? m->batchCount - d->firstBatch
                                    : d->batchCount) ||
         (m->cardStripCount && rd__vu_extended() && rd__mesh_update_kept(mesh.id)))) {
        rd__texlock_wait();
        m = rd__mesh_rec(mesh.id);
    }
    if (!m || !m->vu || !d) {
        rd__ledger_draw_out(m, mesh.id, RD_LEDGER_NO_RECORD);
        return;
    }
    if (!rd__draw_filter_pass(key)) {
        rd__ledger_draw_out(m, mesh.id, RD_LEDGER_FILTER);
        return;
    }
    uint32_t first = d->firstBatch, n = d->batchCount;
    if (first >= m->batchCount) {
        rd__ledger_draw_out(m, mesh.id, RD_LEDGER_BATCHES);
        return;
    }
    if (n == 0 || first + n > m->batchCount) {
        n = m->batchCount - first;
    }
    m->lastUsed = g_rd.frameCounter;
    RdVuPayload p;
    memset(&p, 0, sizeof(p));
    p.code = d->code;
    p.clip = d->clip;
    p.prog = (uint8_t)d->prog;
    p.scroll = d->scroll;
    p.firstBatch = first;
    p.batchCount = n;
    p.boneQw = d->bones ? (d->boneQw > 240 ? 240 : d->boneQw) : 0;
    p.qwPerVertex = m->qwPerVertex;
    if (d->materials) {
        rd__log_once(RD_ONCE_VU_MATERIALS,
                     "RdVuDraw.materials is recorded, not applied: draws take the GS state");
        p.materialCount = m->materialCount;
    }
    /* the card verdicts of the draw's free-standing strips, in a state
     * other than out of the box (rd_mesh.h RdVuCards), on every device (the
     * record path has the card test everywhere; a dump fills them,
     * rd__vu_cards_fill_frame) */
    const uint8_t *cards = NULL;
    uint32_t cardBytes = 0;
    const int kind = cardKind(p.prog, p.clip);
    if (kind >= 0 && m->cardStripCount && rd__vu_extended() &&
        (kind != VU1REF_CARD_CLUSTER || (d->bones && p.boneQw >= 240u))) {
        cards = meshCards(m, first, n, kind, (const float (*)[4])d->vu.mem,
                          kind == VU1REF_CARD_CLUSTER ? d->bones : NULL, &cardBytes);
    }
    RdCmd *c = pushVu(d->bones ? RDC_SKINNED : RDC_MESH, key, &p, &d->vu, d->bones, NULL,
                      d->materials, cards, cardBytes);
    if (!c) {
        rd__ledger_draw_out(m, mesh.id, RD_LEDGER_RECORD_FULL);
    }
    if (c) {
        rd__ledger_draw(m, mesh.id, first, n);
        c->u[0] = mesh.id;
        /* b[4]: RD_VU_VIEW_*, how the model matrices follow the camera
         * (rd_interp.c's re-base); 0 in older dumps */
        c->b[4] = d->bones ? 0 : d->view;
        /* b[5], f[0]: the clip plane (RdVuDraw.plane, planeOffset), 0 for
         * none and in older dumps; rd_replay.c gives it to VuCB vu_batch.zw */
        if (!d->bones && d->plane != 0) {
            c->b[5] = d->plane;
            c->f[0] = d->planeOffset;
        }
    }
}

void rd_draw_vu_grid(const RdVuGridDraw *d, RdKey key)
{
    if (!d || !d->qw || d->strips == 0 || d->stripLen < 3) {
        return;
    }
    if (!rd__draw_filter_pass(key)) {
        rd__ledger_unnamed_out("(a grid)", RD_LEDGER_FILTER);
        return;
    }
    RdVuPayload p;
    memset(&p, 0, sizeof(p));
    p.code = d->code;
    p.clip = RD_VU_CLIP_REGION;
    p.prog = d->code == 20 ? RD_PROG_GRID : RD_PROG_GRID_LIT;
    p.batchCount = d->strips;
    p.vertsPerBatch = d->stripLen;
    p.qwPerVertex = d->lit ? RD_VU_QW_GRID_LIT : RD_VU_QW_GRID;
    /* Mesh3D.qwc: per strip the VIF qword, tag, colour, the vertices, MSCNT */
    p.streamQw = d->strips * (d->stripLen * p.qwPerVertex + 4);
    uint8_t kind = 0;
    float sx = 0.0f, sy = 0.0f;
    rd__grid_screen_st_take(&kind, &sx, &sy);
    /* a grid of one strip: its card verdict (rd_mesh.h RdVuCards; a grid
     * of two strips or more is joined), as rd_draw_vu's */
    const uint8_t *cards = NULL;
    uint32_t cardBytes = 0;
    if (d->strips == 1 && rd__vu_extended()) {
        cards =
            gridCards((const float (*)[4])d->vu.mem, d->qw, p.qwPerVertex, d->stripLen, &cardBytes);
    }
    RdCmd *c = pushVu(RDC_GRID, key, &p, &d->vu, NULL, d->qw, NULL, cards, cardBytes);
    if (c) {
        /* a strip of stripLen vertices: stripLen - 2 triangles */
        rd__ledger_unnamed_draw("(a grid)", d->strips * (d->stripLen - 2u));
    }
    if (c && kind) {
        /* b[5]: the RdGridSt formula of the STs (rd.h rd_grid_screen_st),
         * f[0], f[1] its sx and sy; 0 in other grids and in older dumps */
        c->b[5] = kind;
        c->f[0] = sx;
        c->f[1] = sy;
    }
}

/* A particle batch drawn with key 0 is keyed here by list and the
 * occurrence order rd_interp.c adds, and a batch interpolates only when its
 * count matches (per particle a jump or an alpha 0 end snaps).  MicroCode.c
 * keys prim_DispParticle's batches by their emitter (mc_HostParticleKey),
 * so a batch another emitter inserts ahead does not shift the match; key 0
 * is left for a batch chained elsewhere. */
static const char kParticleKeyTag;

void rd_draw_vu_particles(const RdVuParticleDraw *d, RdKey key)
{
    if (key == 0) {
        key = RD_KEY(&kParticleKeyTag, rd_current_list(), 18);
    }
    if (!d || !d->qw || d->count == 0) {
        return;
    }
    if (!rd__draw_filter_pass(key)) {
        rd__ledger_unnamed_out("(particles)", RD_LEDGER_FILTER);
        return;
    }
    const uint32_t count = d->count > 80 ? 80 : d->count;
    RdVuList *v = curVu();
    if (v) {
        /* the end-tag quirk check, on a copy (see the file comment) */
        VuParticleOut out;
        memcpy(&s_scratch, &v->ref, sizeof(s_scratch));
        vu1ref_particle(&s_scratch, d->qw, 6 + 2 * count, &out);
        if (out.count == 0 && memcmp(s_scratch.mem, v->ref.mem, 2 * 16) != 0) {
            v->endTagHit = 1;
        }
    }
    RdVuPayload p;
    memset(&p, 0, sizeof(p));
    p.code = 18;
    p.clip = RD_VU_CLIP_REGION;
    p.prog = RD_PROG_PARTICLE;
    p.vertsPerBatch = count;
    p.qwPerVertex = RD_VU_QW_PARTICLE;
    p.streamQw = 6 + 2 * count;
    if (pushVu(RDC_PARTICLES, key, &p, &d->vu, NULL, d->qw, NULL, NULL, 0)) {
        /* a particle: one sprite, two triangles */
        rd__ledger_unnamed_draw("(particles)", 2u * count);
    }
}

/* ------------------------------------------------------------ pipelines
 * The VU families: each drawing VU vertex shader with vu_ps under the
 * states the mesh lists draw with (rd.h's list defaults and the game's
 * register packets): TEST Z GEQUAL with ATE off (lists 0, 6-9, 0x50000),
 * the list 1/2 default 0x5140D and Texture.c's per-texture TEST (ATE
 * GREATER, AFAIL FB_ONLY: the split pair), the list 4 default 0x5C000
 * (DATE, normalised out); Z write on and off; ALPHA off and the material,
 * dissolve, specular, reflection and particle equations 0x44, 0x48, 0x42,
 * 0x68, 0x62 (four hardware paths); SCENE's D32F_S8 (render-to-texture
 * targets have depth too).  The scissor batches' cut pass forces ABE on:
 * the same set.
 * With the vertex pre-pass (g_rd.vuPrepass, the record path; docs/port/
 * PIPELINES.md "The vertex and triangle pre-passes") the meshes and grids
 * draw through vu_main_vs, whose keys carry RD_PROG_PRELIT whatever the
 * program, and the particles through vu_particle_main_vs (RD_PROG_PARTICLE,
 * the particles' program), each also under TEST Z ALWAYS (0x30000), Z
 * write on and off: a VU draw after the game turned the Z test off
 * (queen_barrier_disp.c MakeRefractTexture before the barrier mesh, pool.c
 * copyToWork, staticBlur.c addWork1ToFBWithZ; on a PowerVR a VU pipeline
 * made on first use stalls the picture about 750 ms): 32 keys each.  The
 * program entries draw only the fallback then (the plain or extended
 * module, g_rd.vsFallback), made on first use.  Without the pre-pass every
 * VU draw is the old way: the eleven program entries under the three tests
 * above, 16 keys each.  Both ways draw with vu_ps and vu_texa_ps (VuVSOut:
 * the planes as flat varyings).
 * Then the AFAIL RGB_ONLY half of a material's own TEST (VU_TEST_AT_GT64_RGBONLY: the
 * TEST the disc's model data writes before a mesh or grid, ATE GREATER with
 * its own AREF, AFAIL RGB_ONLY, Z GEQUAL; no game-code literal, so the list
 * defaults above never had it): the failing pixels' pass writes R, G and B
 * without Z (colour mask 7, Z write off; rd_pipeline.c
 * rd__plan_screen_draw_ex), under ABE off, the LERP (0x44) and Cs*FIX + Cd
 * (mode 0, the premultiplied add's path), the blends the dumps show it
 * with; the passing pixels' pass is a key above.  6 more keys a shader, 9
 * at a fractional scale with the vu_np_ps twins (a
 * PowerVR phone's first-use lines: blend 4 and 12, mask 7,
 * vu_prelit_merge_vs and vu_grid_spec_merge_vs with vu_np_ps, 0.6-0.8 s
 * each). */
static uint32_t addVuPlan(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint64_t test, int zw,
                          int blend, uint8_t prog, uint8_t vs)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(test);
    s.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
    s.ds.abe = blend >= 0;
    s.ds.blend = (uint8_t)(blend >= 0 ? blend : 0);
    RdDrawPass dp[2];
    const int np = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                        RHI_FMT_D32F_S8, dp);
    /* vu_ps and, for a 24- or 16-bit texture under AEM, vu_texa_ps */
    for (int i = 0; i < np * 2; i++) {
        RdPipeKeyInt k = dp[i / 2].key;
        k.gs.program = prog;
        k.vs = vs;
        k.fs = (i & 1) ? RD_FS_VU_TEXA : RD_FS_VU;
        n = rd__add_pipe_key(out, max, n, &k);
        n = rd__vu_pixel_fs_enum(out, max, n, &k); /* rd_pixel_plan.c */
    }
    return n;
}

static uint32_t lampsMsKeys(RdPipeKeyInt *out, uint32_t max, uint32_t n, bool with);

/* The lamps' 4-sample keys (rd_bench_pipes.h): in the start-up set
   (enumerateVuDraws), and the keys the rc bench's LAMPS4 makes again */
uint32_t rd__lamps_ms_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    return lampsMsKeys(out, max, n, rd__ppj_base_with());
}

static uint32_t lampsMsKeys(RdPipeKeyInt *out, uint32_t max, uint32_t n, bool with)
{
    /* the lamps' meshes in their 4-sample pass (rd_lamps.h LOWRESMS, list 7
       on WORK2; a key there is the same key at 4 samples, rd_pipeline.c
       drawKeyTurned): opaque under Z GEQUAL, Z write off and on, through the
       vertex shader the mesh draws take and vu_ps (WORK2 is at the GS
       size: the planes kept), and with the native draw on its two prelit
       forms with vu_np_ps.  The PowerVR phone made these six in play
       (rc21's log, list 7: vu_merge_main_vs + vu_ps and the native prelit
       and marks merge builds + vu_np_ps, blend 12, zwrite 0 and 1) */
    if (rd__lamps_lowres_ms()) {
        for (int zw = 0; zw < 2; zw++) {
            RdStateBlock s;
            rd__reset_state_block(&s);
            s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
            s.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
            RdDrawPass dp[2];
            const int np = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD,
                                                RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, dp);
            for (int i = 0; i < np; i++) {
                RdPipeKeyInt k = dp[i].key;
                k.gs.program = RD_PROG_PRELIT;
                k.vs = with ? RD_VS_VU_MAIN : RD_VS_VU_PRELIT;
                k.fs = RD_FS_VU;
                k.gs.msaa = 4;
                n = rd__add_pipe_key(out, max, n, &k);
                if (rd_native_draw_on()) {
                    k.fs = RD_FS_VU_NP;
                    k.gs.nodual = (uint8_t)(k.gs.nodual & ~(RD_NODUAL_NODISCARD | RD_NODUAL_FAST));
                    for (uint8_t vs = RD_VS_VU_NATIVE; vs <= RD_VS_VU_NATIVE_MARKS; vs++) {
                        if (g_rd.vs[vs].id) {
                            k.vs = vs;
                            n = rd__add_pipe_key(out, max, n, &k);
                        }
                    }
                }
            }
        }
    }
    return n;
}

/* ATE GREATER AREF 0x40 AFAIL RGB_ONLY, ZTE, Z GEQUAL: the AREF is no key
 * field (the dumps' materials take 0x01, 0x30, 0x40, 0x46 and 0x5A) */
#define VU_TEST_AT_GT64_RGBONLY 0x5340Dull

/* second: the keys of the draws the other way than the start-up set's, on a
   device with the pre-pass (rd__vu_second_raw): with it where it is timed in
   play (rd_pp_judge_run.h: the set draws without it), else without it */
static uint32_t enumerateVuDraws(RdPipeKeyInt *out, uint32_t max, uint32_t n, bool second)
{
    static const uint64_t kTests[] = {RD_TEST_Z_GEQUAL, RD_TEST_AT_GT64_FBONLY,
                                      RD_TEST_DATE1_Z_GEQUAL, RD_TEST_Z_ALWAYS};
    static const int kBlends[] = {-1, RD_BLEND_LERP_AS, RD_BLEND_CS_AS_ADD_CD,
                                  RD_BLEND_CD_SUB_CS_AS};
    uint8_t vsList[RD_VS_VU_PARTICLE - RD_VS_VU_PRELIT + 1], progList[sizeof(vsList)];
    uint32_t nv = 0;
    const bool with = g_rd.vuPrepass && rd__ppj_base_with() != second;
    if (with) {
        vsList[nv] = RD_VS_VU_MAIN;
        progList[nv++] = RD_PROG_PRELIT;
        vsList[nv] = RD_VS_VU_PARTICLE_MAIN;
        progList[nv++] = RD_PROG_PARTICLE;
    } else {
        for (uint8_t vs = RD_VS_VU_PRELIT; vs <= RD_VS_VU_PARTICLE; vs++) {
            uint8_t prog = RD_PROG_PRELIT;
            for (size_t i = 0; i < sizeof(kRows) / sizeof(kRows[0]); i++) {
                if (kRows[i].vs == vs) {
                    prog = kRows[i].prog;
                }
            }
            vsList[nv] = vs;
            progList[nv++] = prog;
        }
    }
    const uint32_t vuFirst = n; /* the VU keys from here (the native draw's derive) */
    /* Z ALWAYS (the last test) not without the pre-pass on the device */
    const size_t nt = sizeof(kTests) / sizeof(kTests[0]) - (g_rd.vuPrepass ? 0u : 1u);
    for (uint32_t v = 0; v < nv; v++) {
        for (size_t t = 0; t < nt; t++) {
            for (int zw = 0; zw < 2; zw++) {
                for (size_t b = 0; b < sizeof(kBlends) / sizeof(kBlends[0]); b++) {
                    n = addVuPlan(out, max, n, kTests[t], zw, kBlends[b], progList[v], vsList[v]);
                }
            }
        }
        /* the material TEST's RGB_ONLY half (its Z write on: the failing
         * pass's key is the same with it off) */
        static const int kRgbOnlyBlends[] = {-1, RD_BLEND_LERP_AS, RD_BLEND_CS_FIX_ADD_CD};
        for (size_t b = 0; b < sizeof(kRgbOnlyBlends) / sizeof(kRgbOnlyBlends[0]); b++) {
            n = addVuPlan(out, max, n, VU_TEST_AT_GT64_RGBONLY, 1, kRgbOnlyBlends[b], progList[v],
                          vsList[v]);
        }
    }
    /* the light sources with the glow off (rd_glow_source.c), through every
       vertex shader above but the particles' */
    for (uint32_t v = 0; v < nv; v++) {
        if (progList[v] != RD_PROG_PARTICLE) {
            n = rd__glow_source_keys(out, max, n, progList[v], vsList[v]);
        }
    }
    /* the native draw's keys (rd_native.h; review M2): derived from the
       reference's VU keys this set holds (the same states, the vertex
       shader swapped, the pixel shader its no-planes build, the bits the
       native draw takes off cleared), not from the state matrix; the
       skinned, grid and marks forms without the Z ALWAYS and DATE keys
       (the record path's and the shadows' states) */
    if (rd_native_draw_on() && !second) {
        const uint32_t end = n < max ? n : max;
        uint32_t ref = 0, perVs[RD_VS_COUNT];
        memset(perVs, 0, sizeof(perVs));
        const uint32_t n0 = n;
        for (uint32_t i = vuFirst; i < end; i++) {
            const RdPipeKeyInt r = out[i];
            const uint8_t fs = rd__native_fs(r.fs);
            if ((r.vs != RD_VS_VU_MAIN &&
                 !(r.vs >= RD_VS_VU_PRELIT && r.vs <= RD_VS_VU_GRID_SPEC)) ||
                fs == RD_NATIVE_FS_NONE || r.dst == RHI_DST_READ_STORAGE) {
                continue;
            }
            ref++;
            for (uint8_t vs = RD_VS_VU_NATIVE; vs < RD_VS_COUNT; vs++) {
                if (!rd__vs_is_native(vs) || !g_rd.vs[vs].id) {
                    continue;
                }
                const bool narrow = vs != RD_VS_VU_NATIVE && vs != RD_VS_VU_NATIVE_LIT;
                if (narrow && (r.gs.ztst == RD_ZTST_ALWAYS || r.gs.date != RD_DATE_OFF)) {
                    continue;
                }
                RdPipeKeyInt k = r;
                k.vs = vs;
                k.fs = fs;
                k.gs.program = RD_PROG_PRELIT;
                k.gs.nodual = (uint8_t)(k.gs.nodual & ~(RD_NODUAL_NODISCARD | RD_NODUAL_FAST));
                const uint32_t before = n;
                n = rd__add_pipe_key(out, max, n, &k);
                perVs[vs] += n != before ? 1u : 0u;
            }
        }
        static bool said; /* once a run */
        if (!said) {
            said = true;
            rd__log("native draw: %u keys in the start-up set from its %u reference VU keys "
                    "(vu_native_prelit_vs %u, its marks form %u, vu_native_lit_vs %u, its marks "
                    "form %u, vu_native_skin_vs %u, vu_native_grid_vs %u), the set %u keys of "
                    "%u at most",
                    n - n0, ref, perVs[RD_VS_VU_NATIVE], perVs[RD_VS_VU_NATIVE_MARKS],
                    perVs[RD_VS_VU_NATIVE_LIT], perVs[RD_VS_VU_NATIVE_LIT_MARKS],
                    perVs[RD_VS_VU_NATIVE_SKIN], perVs[RD_VS_VU_NATIVE_GRID], n, max);
        }
    }
    /* the lamps' meshes in their 4-sample pass (rd__lamps_ms_keys) */
    const uint32_t lamps = n < max ? n : max;
    n = lampsMsKeys(out, max, n, with);
    if (second) {
        uint32_t kept = lamps;
        for (uint32_t i = lamps; i < n && i < max; i++) {
            if (out[i].vs == (with ? RD_VS_VU_MAIN : RD_VS_VU_PRELIT)) {
                out[kept++] = out[i]; /* the native draw's are the start-up set's */
            }
        }
        n = kept;
    }
    return n;
}

static uint32_t preStageKeys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

uint32_t rd__vu_second_raw(RdPipeKeyInt *out, uint32_t max)
{
    /* where it is timed, the record's stages are not the start-up set's either */
    const uint32_t n = rd__ppj_wanted() ? preStageKeys(out, max, 0u) : 0u;
    return enumerateVuDraws(out, max, n, true);
}

/* With the pre-pass the pre-pass's ten entries (rd__vu_pre_key) and the
 * record stages' five point keys (rd__vu_stage_key: the rule, the tick
 * camera test under R and under G, the colour planes, the particles'
 * stage), then the drawing keys (enumerateVuDraws).  One module set on
 * every device and in every state: no variant to choose. */
static uint32_t preStageKeys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    for (uint8_t v = RD_VS_VU_PRE_FIRST; v <= RD_VS_VU_PRE_LAST; v++) {
        const RdPipeKeyInt k = rd__vu_pre_key(v);
        n = rd__add_pipe_key(out, max, n, &k);
    }

    static const struct {
        uint8_t vs, mask;
    } kStages[] = {{RD_VS_VU_TRI_RULE_PRE, 0xF},
                   {RD_VS_VU_TRI_TICK_PRE, 0x1},
                   {RD_VS_VU_TRI_TICK_PRE, 0x2},
                   {RD_VS_VU_TRI_PLANES_PRE, 0xF},
                   {RD_VS_VU_PARTICLE_PRE, 0xF}};

    for (size_t i = 0; i < sizeof(kStages) / sizeof(kStages[0]); i++) {
        const RdPipeKeyInt k = rd__vu_stage_key(kStages[i].vs, kStages[i].mask);
        n = rd__add_pipe_key(out, max, n, &k);
    }
    return n;
}

uint32_t rd__enumerate_reachable_vu(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (rd__ppj_base_with()) {
        n = preStageKeys(out, max, n);
    }
    rd__ppj_set_changed(); /* the keys may be others: what the draws ask for learnt again */
    return enumerateVuDraws(out, max, n, false);
}
