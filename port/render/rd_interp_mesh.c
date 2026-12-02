/* rd_interp_mesh.c: what the interpolation (rd_interp.c) reads from a
 * mesh's stream alone, kept while the stream is unchanged (rd_internal.h
 * RdMeshRec.streamSerial: a new serial at every write of a stream, its kept
 * versions with it).
 *
 * The pivots the rotations turn about.  A skinned draw's bone is the node
 * times the cluster (bind) inverse, so its translation is not the joint:
 * blended about it, a turning limb would leave its joint.  Each bone's
 * pivot is the weighted centroid of the mesh vertices bound to it (the
 * stream's weight qword: VU address bone * 4 + 16 and weight, twice); a
 * rigid mesh's is its vertices' centroid.  Both in the mesh's space, so the
 * part's middle follows the straight line between its two ticks, as an
 * element-wise blend has it, and the turn is blended about it.  A skinned
 * mesh's pivots were made again at every present (0.12 ms a present on
 * lavapipe on the rc10 phone dump, build-host/tmp/v098/evidence/rscan/):
 * they are kept per (mesh, serial, stream, vertex count) across presents
 * and ticks; a record with no serial (a test's own) is made again at every
 * present, as before.
 *
 * The same shape.  A mesh draw matched across the ticks whose two streams
 * (prev's at its frame, cur's at its, rd__mesh_stream_at) are other buffers
 * was compared whole at every present (rd_interp.c morphDraw: equal, the
 * draw keeps the live stream; unequal, a scratch mesh holds the blend).  A
 * stream version is written only through rd_update_vu_mesh (the live
 * stream, and the kept copy it makes first) or at its mesh's creation, each
 * giving the mesh a new serial, so the verdict is kept per (both meshes,
 * both serials, both buffers, the size): the later presents of a tick, and
 * the ticks whose two meshes did not change, compare nothing.  (The replay
 * tool loads each dump's meshes on their own, so every matched mesh of its
 * --interp pair is two buffers of the same bytes, compared whole: 0.28 ms a
 * present on lavapipe; the game's own frames share one mesh between the
 * ticks where it did not change, the same buffer, not compared.) */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_interp_pair.h"
#include "rd_mesh.h"

/* ------------------------------------------------------------- the line
 *
 * The 10 s line (rd_interp.c presentLog): of the asks since the last line,
 * those an earlier present's work served */
static uint64_t s_keepAsk[RD_KEEP_COUNT], s_keepHit[RD_KEEP_COUNT];

void rd__interp_keep_note(int what, bool kept)
{
    if (what >= 0 && what < RD_KEEP_COUNT) {
        s_keepAsk[what]++;
        s_keepHit[what] += kept;
    }
}

void rd__interp_keeps_log(void)
{
    const uint64_t *a = s_keepAsk, *h = s_keepHit;
    uint64_t spans, spansKept;
    rd__alpha_span_take(&spans, &spansKept);
    rd__log("interp: kept from an earlier present (the rest made again): %llu of %llu "
            "comparisons of two ticks' mesh streams, %llu of %llu skinned meshes' pivots, %llu "
            "of %llu shadow volumes' prism pairs, %llu of %llu bones' polar decompositions; the "
            "replays' mesh alpha spans: %llu of %llu kept",
            (unsigned long long)h[RD_KEEP_SHAPE], (unsigned long long)a[RD_KEEP_SHAPE],
            (unsigned long long)h[RD_KEEP_PIVOTS], (unsigned long long)a[RD_KEEP_PIVOTS],
            (unsigned long long)h[RD_KEEP_PRISMS], (unsigned long long)a[RD_KEEP_PRISMS],
            (unsigned long long)h[RD_KEEP_POLAR], (unsigned long long)a[RD_KEEP_POLAR],
            (unsigned long long)spansKept, (unsigned long long)spans);
    memset(s_keepAsk, 0, sizeof(s_keepAsk));
    memset(s_keepHit, 0, sizeof(s_keepHit));
}

/* ---------------------------------------------------------------- pivots */

/* The pivots kept by mesh: PIVOT_MEMO entries (a power of two) found by
 * the mesh's hash and up to PIVOT_PROBE after it, allocated at the first
 * ask.  A miss takes the mesh's own stale entry, else a free one, else the
 * one the longest unused (by present).  It was 32 entries at one place a
 * mesh: a phone's cutscenes with 40 to 66 skinned meshes a present kept 28
 * to 47 % of the asks (meshes whose places met made them again at every
 * present); the values are the same function of the same stream
 * either way, so only how often they are made changes */
#define PIVOT_MEMO 256u
#define PIVOT_PROBE 8u

typedef struct PivotMemo {
    uint64_t serial;
    const void *stream;
    uint32_t mesh, vertices;
    uint32_t used;                    /* the present that last asked (0: free) */
    double pivot[RD_INTERP_BONES][4]; /* x, y, z, weight */
} PivotMemo;

static PivotMemo *s_pivots;    /* PIVOT_MEMO, made at the first ask */
static bool s_pivotsFailed;    /* the allocation failed: made at every ask */
static PivotMemo s_pivotOwn;   /* a record's with no serial, or no table */
static PivotMemo *s_pivotLast; /* the last answer's entry */
static uint32_t s_pivotUse = 1;
static uint64_t s_pivotMade, s_pivotKept; /* the tests' counts */

/* the mesh of the last answer this present (0: none) */
static uint32_t s_pivotMesh;

void rd__interp_pivots_present(void)
{
    s_pivotMesh = 0;
    s_pivotUse = s_pivotUse + 1u ? s_pivotUse + 1u : 1u; /* 0 is a free entry's */
}

void rd__interp_pivot_counts(uint64_t *made, uint64_t *kept)
{
    if (made) {
        *made = s_pivotMade;
    }
    if (kept) {
        *kept = s_pivotKept;
    }
}

/* the entry mesh's pivots are kept in, or will be made into */
static PivotMemo *pivotEntry(uint32_t meshId, const RdMeshRec *m, bool *kept)
{
    *kept = false;
    if (!s_pivots && !s_pivotsFailed) {
        s_pivots = calloc(PIVOT_MEMO, sizeof(PivotMemo));
        s_pivotsFailed = s_pivots == NULL;
    }
    if (!s_pivots) {
        return &s_pivotOwn;
    }
    const uint32_t at = (meshId * 2654435761u) >> 24;
    PivotMemo *own = NULL, *free_ = NULL, *old = NULL;
    for (uint32_t k = 0; k < PIVOT_PROBE; k++) {
        PivotMemo *e = &s_pivots[(at + k) & (PIVOT_MEMO - 1u)];
        if (e->used && e->mesh == meshId) {
            if (e->serial == m->streamSerial && e->stream == m->stream &&
                e->vertices == m->vertexCount) {
                *kept = true;
                return e;
            }
            own = e; /* the mesh's, of a stream since rewritten */
        } else if (!e->used) {
            free_ = free_ ? free_ : e;
        } else if (!old || s_pivotUse - e->used > s_pivotUse - old->used) {
            old = e;
        }
    }
    return own ? own : (free_ ? free_ : old);
}

const double (*rd__interp_skin_pivots(uint32_t meshId))[4]
{
    if (meshId == s_pivotMesh && s_pivotLast) {
        return (const double (*)[4])s_pivotLast->pivot;
    }
    s_pivotMesh = meshId;
    const RdMeshRec *m = rd__mesh_rec(meshId);
    const bool ok = m && m->vu && m->qwPerVertex == RD_VU_QW_SKIN && m->stream;
    bool kept = false;
    PivotMemo *e = ok && m->streamSerial ? pivotEntry(meshId, m, &kept) : &s_pivotOwn;
    double (*pivot)[4] = e->pivot;
    s_pivotLast = e;
    rd__interp_keep_note(RD_KEEP_PIVOTS, kept);
    if (kept) {
        e->used = s_pivotUse;
        s_pivotKept++;
        return (const double (*)[4])pivot; /* the same stream's */
    }
    memset(pivot, 0, sizeof(e->pivot));
    e->mesh = 0; /* made below, or none */
    e->used = 0;
    if (!ok) {
        return (const double (*)[4])pivot;
    }
    s_pivotMade++;
    for (uint32_t v = 0; v < m->vertexCount; v++) {
        const float *pos = m->stream[(size_t)v * RD_VU_QW_SKIN];
        const float *wt = m->stream[(size_t)v * RD_VU_QW_SKIN + 2];
        for (int k = 0; k < 2; k++) {
            uint32_t addr;
            memcpy(&addr, &wt[k * 2], 4);
            const float w = wt[k * 2 + 1];
            if (addr < 16u || ((addr - 16u) & 3u) != 0u || (addr - 16u) / 4u >= RD_INTERP_BONES ||
                !(w > 0.0f) || !isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2])) {
                continue;
            }
            double *pv = pivot[(addr - 16u) / 4u];
            pv[0] += w * pos[0];
            pv[1] += w * pos[1];
            pv[2] += w * pos[2];
            pv[3] += w;
        }
    }
    for (int b = 0; b < RD_INTERP_BONES; b++) {
        if (pivot[b][3] > 0.0) {
            for (int k = 0; k < 3; k++) {
                pivot[b][k] /= pivot[b][3];
            }
        }
    }
    if (e != &s_pivotOwn) {
        e->mesh = meshId;
        e->serial = m->streamSerial;
        e->stream = m->stream;
        e->vertices = m->vertexCount;
        e->used = s_pivotUse;
    }
    return (const double (*)[4])pivot;
}

/* A rigid mesh's centroid, kept as the pivots are: per (mesh, serial,
 * stream, vertex count, layout), every vertex read again only when the
 * stream was written; a record with no serial, and ICO_RD_PAIR_EVERY
 * (rd_interp_pair.h), at every ask */
#define CENTROID_MEMO 256

typedef struct CentroidMemo {
    uint64_t serial;
    const void *stream;
    uint32_t mesh, vertices, qpv;
    bool ok;
    double c[3];
} CentroidMemo;

static CentroidMemo s_centroid[CENTROID_MEMO];

static uint64_t s_centroidMade, s_centroidKept; /* the tests' counts */

void rd__interp_centroid_counts(uint64_t *made, uint64_t *kept)
{
    if (made) {
        *made = s_centroidMade;
    }
    if (kept) {
        *kept = s_centroidKept;
    }
}

static bool centroidOf(const RdMeshRec *m, double out[3]);

bool rd__interp_mesh_centroid(uint32_t meshId, double out[3])
{
    const RdMeshRec *m = rd__mesh_rec(meshId);
    if (!m || !m->vu || !m->stream || m->vertexCount == 0 || m->qwPerVertex == 0) {
        return false;
    }
    if (!m->streamSerial || rd__pair_every()) {
        s_centroidMade++;
        return centroidOf(m, out);
    }
    const uint32_t at = (meshId * 2654435761u) >> 24 & (CENTROID_MEMO - 1u);
    CentroidMemo *e = &s_centroid[at];
    if (e->mesh == meshId && e->serial == m->streamSerial && e->stream == (const void *)m->stream &&
        e->vertices == m->vertexCount && e->qpv == m->qwPerVertex) {
        s_centroidKept++;
        memcpy(out, e->c, sizeof(e->c));
        return e->ok;
    }
    s_centroidMade++;
    e->ok = centroidOf(m, e->c);
    e->mesh = meshId;
    e->serial = m->streamSerial;
    e->stream = m->stream;
    e->vertices = m->vertexCount;
    e->qpv = m->qwPerVertex;
    memcpy(out, e->c, sizeof(e->c));
    return e->ok;
}

static bool centroidOf(const RdMeshRec *m, double out[3])
{
    double s[3] = {0.0, 0.0, 0.0};
    uint32_t n = 0;
    for (uint32_t v = 0; v < m->vertexCount; v++) {
        const float *pos = m->stream[(size_t)v * m->qwPerVertex];
        if (isfinite(pos[0]) && isfinite(pos[1]) && isfinite(pos[2])) {
            s[0] += pos[0];
            s[1] += pos[1];
            s[2] += pos[2];
            n++;
        }
    }
    if (n == 0) {
        return false;
    }
    for (int k = 0; k < 3; k++) {
        out[k] = s[k] / n;
    }
    return true;
}

/* ------------------------------------------------------------ same shape */

#define SAME_MEMO 256

typedef struct SameMemo {
    uint64_t pSerial, cSerial;
    const void *ps, *cs;
    size_t size;
    uint32_t pMesh, cMesh;
    bool same;
} SameMemo;

static SameMemo s_same[SAME_MEMO];

static uint32_t s_sameCompared, s_sameKept; /* the tests' counts */

bool rd__interp_streams_same(uint32_t pMesh, const RdMeshRec *mp, const float (*ps)[4],
                             uint32_t cMesh, const RdMeshRec *mc, const float (*cs)[4], size_t size)
{
    if (ps == cs) {
        return true;
    }
    if (!mp || !mc || !mp->streamSerial || !mc->streamSerial) {
        s_sameCompared++;
        rd__interp_keep_note(RD_KEEP_SHAPE, false);
        return memcmp(ps, cs, size) == 0; /* no serial: nothing to keep it by */
    }
    const uint32_t h = (pMesh * 2654435761u) ^ (cMesh * 40503u);
    SameMemo *e = &s_same[(h >> 8) % SAME_MEMO];
    if (e->pMesh == pMesh && e->cMesh == cMesh && e->pSerial == mp->streamSerial &&
        e->cSerial == mc->streamSerial && e->ps == (const void *)ps && e->cs == (const void *)cs &&
        e->size == size) {
        s_sameKept++;
        rd__interp_keep_note(RD_KEEP_SHAPE, true);
        return e->same;
    }
    s_sameCompared++;
    rd__interp_keep_note(RD_KEEP_SHAPE, false);
    e->same = memcmp(ps, cs, size) == 0;
    e->pMesh = pMesh;
    e->cMesh = cMesh;
    e->pSerial = mp->streamSerial;
    e->cSerial = mc->streamSerial;
    e->ps = ps;
    e->cs = cs;
    e->size = size;
    return e->same;
}

void rd__interp_streams_counts(uint32_t *compared, uint32_t *kept)
{
    if (compared) {
        *compared = s_sameCompared;
    }
    if (kept) {
        *kept = s_sameKept;
    }
}
