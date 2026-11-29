/* rd_arena_guard.c: no write into a mesh range an unfinished picture may
 * still read: the counts, the tests' in-place word, late read and trace
 * (rd_arena_guard.h; the spans themselves are rd_mesh.c's). */
#include "rd_arena_guard.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_overlap.h"

static RdArenaCounts s_c;
static int s_inPlace = -1; /* ICO_RD_ARENA_IN_PLACE, read once */
static bool s_late;
/* the rc bench's (rd__arena_bench_in_place, rd__arena_bench_once): its old
   write, its next upload's re-placement and the upload that writes it */
static bool s_benchForce, s_benchOnce, s_benchUpload;

static struct {
    bool on;
    RdArenaRange *r;
    size_t n, cap;
} s_trace;

/* the rewrites of the last replays (RdPerfRecord.replay), by replay % 4 */
#define RD_ARENA_KEPT 4
static RdArenaRewrites s_kept[RD_ARENA_KEPT];

bool rd__arena_in_place(void)
{
    if (s_inPlace < 0) {
        const char *e = getenv("ICO_RD_ARENA_IN_PLACE");
        s_inPlace = e != NULL && strcmp(e, "1") == 0 ? 1 : 0;
        if (s_inPlace) {
            rd__log("mesh arena: the tests' ICO_RD_ARENA_IN_PLACE=1: a mesh written again is "
                    "written in place, over the range the pictures before drew from (the old "
                    "way)");
        }
    }
    s_benchUpload = s_benchOnce;
    s_benchOnce = false;
    return s_inPlace != 0 || s_benchForce || s_benchUpload;
}

void rd__arena_bench_in_place(int on)
{
    s_benchForce = on > 0;
}

void rd__arena_bench_once(void)
{
    s_benchOnce = true;
}

static void traceAdd(uint8_t chunk, uint8_t write, uint64_t off, uint64_t size)
{
    if (!s_trace.on || size == 0) {
        return;
    }
    if (s_trace.n == s_trace.cap) {
        const size_t cap = s_trace.cap ? s_trace.cap * 2u : 1024u;
        RdArenaRange *p = realloc(s_trace.r, cap * sizeof(*p));
        if (!p) {
            return;
        }
        s_trace.r = p;
        s_trace.cap = cap;
    }
    RdArenaRange *e = &s_trace.r[s_trace.n++];
    e->replay = g_rd.replayCounter;
    e->chunk = chunk;
    e->write = write;
    e->off = off;
    e->size = size;
}

static RdArenaRewrites *keptNow(void)
{
    const uint32_t r = g_rdPerf.replay;
    RdArenaRewrites *e = &s_kept[r % RD_ARENA_KEPT];
    if (e->replay != r) {
        memset(e, 0, sizeof(*e));
        e->replay = r;
    }
    return e;
}

void rd__arena_rewrite(const RdMeshRec *m, bool inPlace, bool lists, uint64_t bytes)
{
    if (s_benchUpload) {
        s_c.benchPlaced++; /* the bench's re-placement, the GPU idle: no rewrite of play's */
        return;
    }
    s_c.rewrites++;
    s_c.bytes += bytes;
    bool over = false;
    if (inPlace) {
        s_c.inPlace++;
        /* drawn from by a replay whose frame slot this one did not wait for
           (rd_arena_guard.h: replay R + RHI_FRAMES_IN_FLIGHT is the first
           to know replay R finished) */
        over =
            m->gpuReadReplay != 0 && m->gpuReadReplay + RHI_FRAMES_IN_FLIGHT > g_rd.replayCounter;
        if (over) {
            s_c.inPlaceOver++;
            s_c.inPlaceBytes += bytes;
            rd__overlap_in_place(bytes);
        }
    } else {
        s_c.fresh++;
        s_c.freshLists += lists ? 1u : 0u;
    }
    RdArenaRewrites *e = keptNow();
    e->meshes++;
    e->inPlace += inPlace ? 1u : 0u;
    e->bytes += bytes;
    if (e->named < RD_ARENA_NAMED) {
        snprintf(e->name[e->named], RD_ARENA_NAME, "%.23s", m->name[0] ? m->name : "-");
        e->namedInPlace[e->named] = inPlace ? 1u : 0u;
        e->named++;
    }
}

void rd__arena_replay(void)
{
    (void)keptNow();
}

void rd__arena_ring(void)
{
    s_c.ring++;
}

void rd__arena_retired(uint64_t nowBytes)
{
    s_c.retiredNow = nowBytes;
    if (nowBytes > s_c.retiredPeak) {
        s_c.retiredPeak = nowBytes;
    }
}

void rd__arena_lost(uint64_t bytes)
{
    if (s_c.lost == 0) {
        rd__log("mesh arena: no memory for the retired spans' list: a span let go is kept out "
                "of use for good (arena space lost, never a range reused early)");
    }
    s_c.lost += bytes;
}

void rd__arena_write(uint8_t chunk, uint64_t off, uint64_t size)
{
    traceAdd(chunk, 1, off, size);
}

void rd__arena_read(RdMeshRec *m, RhiBuffer *buf, uint64_t *bufSize, uint64_t *streamOff,
                    uint64_t *indexOff, uint64_t *streamSize)
{
    const uint32_t r = g_rd.replayCounter;
    uint8_t chunk = m->gpuChunk;
    if (s_late && m->gpuRewriteReplay == r && m->gpuPrevChunk != 0) {
        /* the fault model: as the picture before drew it */
        chunk = m->gpuPrevChunk;
        *buf = rd__mesh_gpu_buffer(chunk);
        *bufSize = rd__mesh_gpu_buffer_size(chunk);
        *streamOff = m->gpuPrevOff;
        *indexOff = m->gpuPrevIndexOff;
        *streamSize = m->gpuPrevStreamBytes;
        s_c.lateReads++;
    }
    if (m->gpuReadReplay != r) {
        m->gpuReadReplay = r;
        traceAdd(chunk, 0, *streamOff, *streamSize);
        traceAdd(chunk, 0, *indexOff, m->gpuIndexBytes ? m->gpuIndexBytes : 4u);
    }
}

void rd__arena_counts(RdArenaCounts *out)
{
    *out = s_c;
}

void rd__arena_reset(void)
{
    memset(&s_c, 0, sizeof(s_c));
    memset(s_kept, 0, sizeof(s_kept));
    s_trace.n = 0;
}

int rd__arena_text(char *out, size_t cap)
{
    return snprintf(out, cap,
                    "the arena's rewrites: %llu meshes written again, %llu into a fresh range "
                    "(%llu with their lists, %llu KB), %llu in place over a range a picture not "
                    "yet past its frame slot's fence drew (%llu in place in all); spans retired "
                    "and not yet free at most %llu KB%s; %llu meshes drawn from the upload ring "
                    "for want of a fresh range",
                    (unsigned long long)s_c.rewrites, (unsigned long long)s_c.fresh,
                    (unsigned long long)s_c.freshLists, (unsigned long long)(s_c.bytes / 1024u),
                    (unsigned long long)s_c.inPlaceOver, (unsigned long long)s_c.inPlace,
                    (unsigned long long)(s_c.retiredPeak / 1024u),
                    s_c.lost ? " (some lost: no memory for their list)" : "",
                    (unsigned long long)s_c.ring);
}

void rd__arena_late_read(bool on)
{
    s_late = on;
}

void rd__arena_trace(bool on)
{
    s_trace.on = on;
    if (on) {
        s_trace.n = 0;
    }
}

const RdArenaRange *rd__arena_trace_get(size_t *n)
{
    *n = s_trace.n;
    return s_trace.r;
}

bool rd__arena_rewrites_of(uint32_t replay, RdArenaRewrites *out)
{
    const RdArenaRewrites *e = &s_kept[replay % RD_ARENA_KEPT];
    if (e->replay != replay || replay == 0) {
        memset(out, 0, sizeof(*out));
        out->replay = replay;
        return false;
    }
    *out = *e;
    return true;
}

bool rd__arena_rewrites_name(const RdArenaRewrites *r, const char *name, bool *inPlace)
{
    if (!r || !name || !name[0]) {
        return false;
    }
    for (uint32_t i = 0; i < r->named && i < RD_ARENA_NAMED; i++) {
        if (strncmp(r->name[i], name, RD_ARENA_NAME - 1) == 0) {
            if (inPlace) {
                *inPlace = r->namedInPlace[i] != 0;
            }
            return true;
        }
    }
    return false;
}
