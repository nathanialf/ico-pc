/* rd_bench_undo.c: the rc bench's lamp frames' undoings (rd_bench.h
 * RD_BENCH_S_PIPES_*, ARENA_OLD, HELD_TWICE; rd_bench_pipes.h): set and put
 * back by rd_bench.c's switches with the render and submit threads idle,
 * their counts (rd_bench_undo_of) and what they made let go with the
 * frame.  Referenced by rd_bench.c alone, so a release program links none
 * of it.
 *
 * ARENA_OLD, the arena as it was before its retired spans: on the frame's
 * first application every retired span is freed at once and the frame's
 * meshes let go at once (the GPU idle: no reader is left), so the next
 * replay's upload places each by first fit in the frame's order, as the
 * old arena placed a frame loaded then (the fix had placed them around the
 * spans retired at the frame's load); its blocks write a rewrite in place
 * (the old write).  Put back, the meshes return to the exact places the fix
 * had them and are written there again in place; applied again, to the
 * places the old rule gave them.  Both copies are the same bytes, so the
 * picture is the same by construction (the picture check holds it).
 *
 * HELD_TWICE: as many bytes as the live check holds in play (the window's
 * count, rd_bench_held_bytes) held once more and written (every page
 * resident, as the held pictures are), let go when it is put back. */
#include "rd_bench.h"
#include "rd_bench_pipes.h"
#include "rd_arena_guard.h"

#include <stdlib.h>
#include <string.h>

/* the frame benched now (rd_bench_apply), the switches' own state */
static RdFrame *s_frame;

static struct {
    bool taken, bKnown;
    uint32_t n, cap;
    uint32_t *id;
    RdMeshPlace *a, *b; /* the fix's places, the old rule's */
    IcoBenchUndo u;
    uint64_t rewrites0, inPlace0;
    bool on;
} s_ar;

static struct {
    size_t set;   /* the window's count */
    void *p;      /* held while the switch is on */
    size_t bytes; /* of p */
    IcoBenchUndo u;
} s_held;

#define HELD_MB_MOST 256u

void rd__bench_undo_frame(RdFrame *f)
{
    s_frame = f;
}

void rd_bench_held_bytes(size_t bytes)
{
    s_held.set = bytes;
}

size_t rd__bench_held_bytes_now(void)
{
    if (s_held.set > 0) {
        return s_held.set;
    }
    const char *e = getenv("ICO_RD_BENCH_HELD_MB"); /* the tests only: no config key */
    const long mb = e != NULL ? strtol(e, NULL, 10) : 0;
    return mb > 0 && mb <= (long)HELD_MB_MOST ? (size_t)mb << 20 : 0u;
}

/* the GPU idle: the frame's pictures all finished */
static void idle(void)
{
    rd_bench_settle();
    if (g_rd.hasDevice && !rhi_device_lost()) {
        rhi_wait_idle();
    }
}

/* the frame's VU meshes held in the arena, each once, in the order the
   upload takes them (rd_upload.c rd__upload_meshes: the lists, then their
   commands) */
static void bench_undo_collect(void)
{
    s_ar.n = 0;
    for (int l = rd__first_list(s_frame != NULL ? (int)s_frame->keep : 0);
         s_frame != NULL && l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &s_frame->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            const RdCmd *c = &cl->cmds[i];
            if (c->type != RDC_MESH && c->type != RDC_SKINNED) {
                continue;
            }
            const RdMeshRec *m = rd__mesh_rec(c->u[0]);
            if (m == NULL || !m->vu || m->transient || m->gpuChunk == 0) {
                continue;
            }
            bool seen = false;
            for (uint32_t k = 0; k < s_ar.n && !seen; k++) {
                seen = s_ar.id[k] == c->u[0];
            }
            if (seen) {
                continue;
            }
            if (s_ar.n == s_ar.cap) {
                const uint32_t cap = s_ar.cap ? s_ar.cap * 2u : 256u;
                uint32_t *id = realloc(s_ar.id, cap * sizeof(*id));
                if (id != NULL) {
                    s_ar.id = id;
                }
                RdMeshPlace *a = realloc(s_ar.a, cap * sizeof(*a));
                if (a != NULL) {
                    s_ar.a = a;
                }
                RdMeshPlace *b = realloc(s_ar.b, cap * sizeof(*b));
                if (b != NULL) {
                    s_ar.b = b;
                }
                if (id == NULL || a == NULL || b == NULL) {
                    return; /* the meshes so far */
                }
                s_ar.cap = cap;
            }
            s_ar.id[s_ar.n] = c->u[0];
            rd__mesh_gpu_place_of(m, &s_ar.a[s_ar.n]);
            s_ar.n++;
        }
    }
}

/* the old rule's places, once the upload after the first application made
   them */
static void takeB(void)
{
    if (s_ar.bKnown || !s_ar.taken) {
        return;
    }
    uint32_t known = 0, moved = 0, chunk = 0;
    for (uint32_t i = 0; i < s_ar.n; i++) {
        rd__mesh_gpu_place_of(rd__mesh_rec(s_ar.id[i]), &s_ar.b[i]);
        if (s_ar.b[i].chunk == 0) {
            continue;
        }
        known++;
        moved += s_ar.b[i].chunk != s_ar.a[i].chunk || s_ar.b[i].off != s_ar.a[i].off ||
                 s_ar.b[i].indexOff != s_ar.a[i].indexOff;
        chunk += s_ar.b[i].chunk != s_ar.a[i].chunk;
    }
    if (known == s_ar.n) {
        s_ar.bKnown = true;
        s_ar.u.placedKnown = 1;
        s_ar.u.moved = moved;
        s_ar.u.chunkMoved = chunk;
    }
}

/* every mesh of the list let go, then each placed at its place in at (NULL:
   none, the next upload places it by first fit); the count placed */
static uint32_t bench_undo_place(const RdMeshPlace *at)
{
    for (uint32_t i = 0; i < s_ar.n; i++) {
        rd__mesh_gpu_drop_now(rd__mesh_rec(s_ar.id[i]));
    }
    uint32_t ok = 0;
    for (uint32_t i = 0; at != NULL && i < s_ar.n; i++) {
        RdMeshRec *m = rd__mesh_rec(s_ar.id[i]);
        ok += m != NULL && rd__mesh_gpu_place_at(m, &at[i]) ? 1u : 0u;
    }
    if (at != NULL) {
        rd__arena_bench_once(); /* written where they now lie, in place */
    }
    return ok;
}

static void arenaSet(void)
{
    idle();
    uint64_t bytes = 0;
    const uint32_t freed = rd__mesh_gpu_free_retired_now(&bytes);
    if (!s_ar.taken) {
        memset(&s_ar.u, 0, sizeof(s_ar.u));
        s_ar.u.kind = ICO_BENCH_UNDO_ARENA;
        bench_undo_collect();
        s_ar.taken = true;
        s_ar.u.meshes = s_ar.n;
        s_ar.u.retiredFreed = freed;
        s_ar.u.retiredBytes = bytes;
        (void)bench_undo_place(NULL); /* the next upload: first fit, in the frame's order */
    } else if (s_ar.bKnown) {
        (void)bench_undo_place(s_ar.b);
    } else {
        (void)bench_undo_place(NULL); /* not uploaded since: first fit again */
    }
    RdArenaCounts c;
    rd__arena_counts(&c);
    s_ar.rewrites0 = c.rewrites;
    s_ar.inPlace0 = c.inPlace;
    rd__arena_bench_in_place(1);
    s_ar.on = true;
}

static void arenaUnset(void)
{
    if (!s_ar.on) {
        return;
    }
    idle();
    takeB();
    RdArenaCounts c;
    rd__arena_counts(&c);
    s_ar.u.rewrites += c.rewrites - s_ar.rewrites0;
    s_ar.u.inPlace += c.inPlace - s_ar.inPlace0;
    rd__arena_bench_in_place(0);
    const uint32_t ok = bench_undo_place(s_ar.a);
    s_ar.u.back = ok;
    s_ar.u.notBack = s_ar.n - ok;
    s_ar.on = false;
}

static void heldSet(void)
{
    const size_t want = rd__bench_held_bytes_now();
    memset(&s_held.u, 0, sizeof(s_held.u));
    s_held.u.kind = ICO_BENCH_UNDO_HELD;
    s_held.u.heldAsked = want;
    free(s_held.p);
    s_held.p = want > 0 ? malloc(want) : NULL;
    s_held.bytes = s_held.p != NULL ? want : 0u;
    if (s_held.p != NULL) {
        memset(s_held.p, 0x5A, s_held.bytes); /* every page written: resident */
    }
    s_held.u.heldWritten = s_held.bytes;
}

static void heldUnset(void)
{
    free(s_held.p);
    s_held.p = NULL;
    s_held.bytes = 0;
}

void rd__bench_undo_set(int sw)
{
    switch (sw) {
    case RD_BENCH_S_PIPES_FRESH:
        rd_bench_pipes_on(RD_BENCH_PIPES_FRESH);
        break;
    case RD_BENCH_S_PIPES_CACHED:
        rd_bench_pipes_on(RD_BENCH_PIPES_CACHED);
        break;
    case RD_BENCH_S_PIPES_LAMPS4:
        rd_bench_pipes_on(RD_BENCH_PIPES_LAMPS4);
        break;
    case RD_BENCH_S_ARENA_OLD:
        arenaSet();
        break;
    case RD_BENCH_S_HELD_TWICE:
        heldSet();
        break;
    default:
        break;
    }
}

void rd__bench_undo_unset(int sw)
{
    switch (sw) {
    case RD_BENCH_S_PIPES_FRESH:
    case RD_BENCH_S_PIPES_CACHED:
    case RD_BENCH_S_PIPES_LAMPS4:
        rd_bench_pipes_off();
        break;
    case RD_BENCH_S_ARENA_OLD:
        arenaUnset();
        break;
    case RD_BENCH_S_HELD_TWICE:
        heldUnset();
        break;
    default:
        break;
    }
}

void rd__bench_undo_forget(void)
{
    rd_bench_pipes_forget();
    if (s_ar.on) {
        arenaUnset();
    }
    free(s_ar.id);
    free(s_ar.a);
    free(s_ar.b);
    memset(&s_ar, 0, sizeof(s_ar));
    heldUnset();
    s_frame = NULL;
}

void rd_bench_undo_of(int sw, IcoBenchUndo *out)
{
    memset(out, 0, sizeof(*out));
    int mode = 0;
    switch (sw) {
    case RD_BENCH_S_PIPES_FRESH:
        mode = RD_BENCH_PIPES_FRESH;
        break;
    case RD_BENCH_S_PIPES_CACHED:
        mode = RD_BENCH_PIPES_CACHED;
        break;
    case RD_BENCH_S_PIPES_LAMPS4:
        mode = RD_BENCH_PIPES_LAMPS4;
        break;
    case RD_BENCH_S_ARENA_OLD:
        *out = s_ar.u; /* the old rule's places read at its last put back */
        return;
    case RD_BENCH_S_HELD_TWICE:
        *out = s_held.u;
        return;
    default:
        return;
    }
    RdBenchPipesCounts c;
    rd_bench_pipes_counts(mode, &c);
    out->kind = ICO_BENCH_UNDO_PIPES;
    out->cacheAsked = mode == RD_BENCH_PIPES_CACHED;
    out->made = c.made;
    out->viaCache = c.viaCache;
    out->noCache = c.noCache;
    out->failed = c.failed;
    out->overBound = c.overBound;
    out->lampsKeys = c.lampsKeys;
    out->binds = c.binds;
    out->turned = c.turned;
    out->notCached = c.notCached;
    out->outside = c.outside;
    out->ms = c.ms;
    out->longestMs = c.longestMs;
}
