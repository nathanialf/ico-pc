/* rd_plain_draw.c: the plain path's draw behind the tests' ICO_RD_PLAIN_DRAW
 * (rd_plain_draw.h says what it does). */
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ico_thread.h"
#include "rd_internal.h"
#include "rd_plain_corner.h"
#include "rd_plain_draw.h"
#include "rd_plain_eval.h"
#include "rd_plain_rule.h" /* rd_plain_verdict, the positions */
#include "rd_plain_tri.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

/* rd_replay_vu.c: a ring range's first qword in t5 */
bool rd__vu_ring_index(uint64_t off, uint64_t size, uint32_t *out);

/* ------------------------------------------------------------- the state */

/* a draw the workers build: its range of the command's list, its flags, the
   ring it is written to (reserved on the render thread) and what came of
   it */
typedef struct PlainVar {
    uint32_t first, count, drawZ;
    uint64_t bOff;   /* the block (dense, other records, triangle qwords) */
    uint32_t listAt; /* its list's place in the command's lists (cached memory) */
    uint32_t q0, blockQw, lo, hi;
    uint32_t n; /* the list's values */
    bool ok;
    /* its counts */
    uint32_t trisIn, written, shared, slots, rec[5];
    uint64_t bytes, unshared;
    char why[64];
} PlainVar;

/* One command of a replay: its inputs (the mesh's own stream and marks, by
   pointer: they do not change within a replay), its vertices' and
   triangles' words once evaluated, its draws */
typedef struct PlainCmd {
    const void *key;
    IcoVuCB cb;
    IcoFrameCB fr;
    uint32_t bones[240][4];
    bool hasBones;
    const uint32_t (*stream)[4];
    uint32_t streamQw;
    const uint8_t *marks;
    uint32_t markBytes, markQw;
    uint32_t zeroWord, first, count;
    const uint32_t *values;
    bool merge;
    char mesh[24];
    RdPlainVtx *vtx;
    /* a triangle's flags word and slot C's lanes (rd_plain_tri_word); a
       vertex's dense GS record (its stride's words, its first triangle's
       anchor in its flags) and its bits (VB_*) */
    uint32_t *tf, *tl, *dense;
    uint8_t *vb;
    uint32_t vtxCap, tfCap, tlCap, denseCap, vbCap, stride;
    PlainVar var[RD_PLAIN_VARS_MAX];
    uint32_t nVar;
    uint32_t *lists; /* the draws' lists (the render thread copies them into the ring) */
    uint32_t listsCap, listsUsed;
    double ms; /* its evaluation's time */
    bool ok;
} PlainCmd;

/* a builder's tables, one a worker and one the render thread's (stamped a
   draw): a shared corner's value by its vertex, position code and side
   band, a triangle's verdict, a vertex's dense record written */
typedef struct Scratch {
    uint32_t *list, listCap; /* the render thread's own builds' list */
    uint32_t *at, *stamp, atCap;
    uint32_t *ver, *verStamp, *dStamp, verCap;
    uint32_t now;
} Scratch;

/* The workers: count threads that take the replay's commands one at a time
   (next) from the moment rd__plain_eval_start hands them out (gen) until
   none is left, then report (left) */
typedef struct Pool {
    bool made;
    int count;
    IcoThread *thread[RD_PLAIN_WORKERS_MAX];
    IcoMutex *mu;
    IcoCond *go, *done;
    uint32_t gen;  /* under mu */
    bool quit;     /* under mu */
    uint32_t left; /* the workers still at it, under mu */
    uint32_t next; /* the next command (atomic) */
    uint32_t n;    /* the commands handed out */
} Pool;

static struct {
    int mode; /* -1 not read */
    uint32_t max;
    bool maxSet;
    int workers; /* -1 not decided; 0 the render thread itself */
    /* the replay's commands */
    PlainCmd *cmds;
    uint32_t nCmd, capCmd, cmdReplay;
    uint8_t *ring; /* the slot's mapped ring while they are built */
    bool running;  /* handed to the workers, not yet joined */
    double startMs;
    PlainCmd *cur; /* the command the render thread's own builds are of */
    Scratch scratch[RD_PLAIN_WORKERS_MAX + 1];
    /* counts over the process */
    uint64_t draws, replays, trisIn, trisOut, values, corners, shared, slots, bytes, bytesUnshared,
        fallbacks, counted, countedValues, renderBuilt;
    uint64_t rec[5];
    /* the evaluation: vertices, the workers' wall and CPU ms, the render
       thread's own ms in the plain path (of it waiting for the workers) */
    uint64_t evalVertices, evalReplays;
    double wallMs, cpuMs, renderMs, waitMs;
    uint32_t lastReplay;
    uint32_t taken; /* draws asked to take (ICO_RD_PLAIN_DRAW_MAX) */
    char lastMesh[24];
    uint32_t lastFirst, lastCount;
    char why[96];
} s_pd = {.mode = -1, .workers = -1};

static Pool s_pool;

int rd_plain_draw_mode(void)
{
    if (s_pd.mode < 0) {
        const char *e = getenv("ICO_RD_PLAIN_DRAW");
        s_pd.mode = e == NULL                 ? RD_PLAIN_DRAW_OFF
                    : strcmp(e, "1") == 0     ? RD_PLAIN_DRAW_ON
                    : strcmp(e, "count") == 0 ? RD_PLAIN_DRAW_COUNT
                                              : RD_PLAIN_DRAW_OFF;
        const char *m = getenv("ICO_RD_PLAIN_DRAW_MAX");
        if (m != NULL && m[0] != '\0') {
            s_pd.max = (uint32_t)strtoul(m, NULL, 10);
            s_pd.maxSet = true;
        }
        if (s_pd.mode != RD_PLAIN_DRAW_OFF) {
            rd__log("plain draw: %s (ICO_RD_PLAIN_DRAW=%s, the tests): every recorded prelit "
                    "mesh draw %s",
                    s_pd.mode == RD_PLAIN_DRAW_ON ? "on" : "counted", e,
                    s_pd.mode == RD_PLAIN_DRAW_ON
                        ? "drawn from the CPU's corners through plain_corner_vs"
                        : "counted, drawn through the record");
        }
    }
    return s_pd.mode;
}

bool rd_plain_draw_on(void)
{
    return rd_plain_draw_mode() == RD_PLAIN_DRAW_ON;
}

int rd_plain_workers_for(int cpus, const char *word)
{
    if (word != NULL && word[0] != '\0') {
        char *end = NULL;
        const long v = strtol(word, &end, 10);
        if (end != word && *end == '\0' && v >= 0) {
            return v > RD_PLAIN_WORKERS_MAX ? RD_PLAIN_WORKERS_MAX : (int)v;
        }
    }
    /* every core but the two the game and the render thread hold */
    const int n = cpus - 2;
    return n < 1 ? (cpus > 1 ? 1 : 0) : (n > RD_PLAIN_WORKERS_MAX ? RD_PLAIN_WORKERS_MAX : n);
}

/* *p holds at least n elements of size bytes */
static bool grow(void **p, uint32_t *cap, uint32_t n, size_t size)
{
    if (n <= *cap) {
        return true;
    }
    void *g = realloc(*p, (size_t)n * size);
    if (g == NULL) {
        return false;
    }
    *p = g;
    *cap = n;
    return true;
}

/* the scratch tables for a command of count vertices, a new stamp */
static bool scratchFor(Scratch *sc, uint32_t count)
{
    const uint32_t atOld = sc->atCap, verOld = sc->verCap;
    if (!grow((void **)&sc->at, &sc->atCap, 8u * count, sizeof(*sc->at)) ||
        !grow((void **)&sc->ver, &sc->verCap, count, sizeof(*sc->ver))) {
        return false;
    }
    bool clear = false;
    if (sc->atCap != atOld || sc->stamp == NULL) {
        void *st = realloc(sc->stamp, (size_t)sc->atCap * sizeof(*sc->stamp));
        if (st == NULL) {
            return false;
        }
        sc->stamp = st;
        clear = true;
    }
    if (sc->verCap != verOld || sc->verStamp == NULL || sc->dStamp == NULL) {
        void *a = realloc(sc->verStamp, (size_t)sc->verCap * sizeof(*sc->verStamp));
        if (a == NULL) {
            return false;
        }
        sc->verStamp = a;
        void *b = realloc(sc->dStamp, (size_t)sc->verCap * sizeof(*sc->dStamp));
        if (b == NULL) {
            return false;
        }
        sc->dStamp = b;
        clear = true;
    }
    if (++sc->now == 0u || clear) {
        memset(sc->stamp, 0, (size_t)sc->atCap * sizeof(*sc->stamp));
        memset(sc->verStamp, 0, (size_t)sc->verCap * sizeof(*sc->verStamp));
        memset(sc->dStamp, 0, (size_t)sc->verCap * sizeof(*sc->dStamp));
        sc->now = 1u;
    }
    return true;
}

static void scratchFree(Scratch *sc)
{
    free(sc->list);
    free(sc->at);
    free(sc->stamp);
    free(sc->ver);
    free(sc->verStamp);
    free(sc->dStamp);
    memset(sc, 0, sizeof(*sc));
}

static RdPlainTriIn triIn(const PlainCmd *c)
{
    const RdPlainTriIn in = {
        &c->cb,    &c->fr,       c->hasBones ? (const uint32_t (*)[4])c->bones : NULL,
        c->stream, c->streamQw,  c->zeroWord,
        c->marks,  c->markBytes, c->markQw};
    return in;
}

static uint32_t maxIndexValue(void)
{
    const uint32_t m = rhi_limits()->maxDrawIndexedIndexValue;
    return m == 0u ? 0xFFFFFFu : (m < 0xFFFFFFFEu ? m : 0xFFFFFFFEu);
}

/* the verdict of command c's triangle j under drawZ (stamped a draw): at |
   exact << 2 | beside << 3 | culled << 4 */
static uint32_t verdictOf(const PlainCmd *c, Scratch *sc, uint32_t j, uint32_t drawZ)
{
    if (sc->verStamp[j] == sc->now) {
        return sc->ver[j];
    }
    uint32_t exact = 0, beside = 0, culled = 0;
    const uint32_t lanes[2] = {c->tl[j] & 255u, c->tl[j] >> 8};
    const uint32_t at = rd_plain_verdict(&c->cb, c->tf[j], lanes, drawZ, &exact, &beside, &culled);
    const uint32_t v = at | (exact << 2) | (beside << 3) | (culled << 4);
    sc->ver[j] = v;
    sc->verStamp[j] = sc->now;
    return v;
}

/* the reserve a draw of count values over vertices lo .. hi needs: the block
   (dense records, three qwords at most a value, a qword a triangle) */
static uint32_t blockQwFor(uint32_t count, uint32_t lo, uint32_t hi, uint32_t stride)
{
    return (hi - lo + 1u) * stride + 3u * count + count / 3u;
}

/* the vertex range of a draw's values (each kick's three vertices) */
static bool rangeOf(const PlainCmd *c, const uint32_t *values, uint32_t count, uint32_t *lo,
                    uint32_t *hi)
{
    const uint32_t kicks = c->count - 2u;
    uint32_t a = UINT32_MAX, b = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t kick = values[i] >> 2, corner = values[i] & 3u;
        if (corner > 2u || kick < c->first + 2u || kick - c->first - 2u >= kicks) {
            return false;
        }
        const uint32_t j = kick - c->first - 2u;
        a = j < a ? j : a;
        b = j + 2u > b ? j + 2u : b;
    }
    *lo = a;
    *hi = b;
    return count != 0u && b - a + 1u <= count + 2u;
}

/* The draw's records and list into the ring (its reserve: block at bOff,
   t5 qword q0, blockQw qwords; the list at lOff, count values at most) from
   command c's words: v's n, ok and counts */
/* the stages' times (rd_plain_cost: one thread; NULL else): the vertices,
   the triangles' flags, the verdicts, the records and lists */
static double *s_stageMs;

/* the vertex bits (PlainCmd.vb) */
#define VB_WRAP 1u /* GS X or Y past 16 bits */
#define VB_SNAP 2u /* a code 36 snap but for VU_F_EXTENDED (rd_plain_corner_cut_position) */
#define VB_GSOK 4u

/* a triangle's words as rd_plain_corner's callers take them */
static void triOf(const PlainCmd *c, uint32_t j, RdPlainTri *t)
{
    memset(t, 0, sizeof(*t));
    t->a[0] = c->tf[j];
    t->c[0] = c->tl[j] & 255u;
    t->c[1] = c->tl[j] >> 8;
    t->ticks = c->cb.tri[2] != 0xFFFFFFFFu;
}

static void buildInto(const PlainCmd *c, Scratch *sc, uint8_t *ring, PlainVar *v, uint32_t *list)
{
    const double tb0 = s_stageMs ? ico_thread_now_ms() : 0.0;
    v->ok = false;
    const uint32_t *values = c->values + v->first;
    const uint32_t count = v->count;
    const uint32_t drawZ = v->drawZ;
    if (!scratchFor(sc, c->count)) {
        snprintf(v->why, sizeof(v->why), "no memory for its tables");
        return;
    }
    const uint32_t rule = c->cb.rec[3];
    const uint32_t mode = rule & ICO_VU_CLIP_MASK;
    const bool chain = (rule & ICO_VU_TRI_CHAIN) != 0u;
    const uint32_t stride = c->stride;
    const RdPlainTriIn in = triIn(c);
    uint8_t *block = ring + v->bOff;
    const uint32_t denseQw = (v->hi - v->lo + 1u) * stride;
    const bool snapOn = (drawZ & ICO_VU_EXTENDED) != 0u;
    const bool planesOn = c->fr.vp[0] != 0.0f;
    uint32_t sparseAt = denseQw, n = 0, kept = 0, shared = 0, written = 0, slots = 0;
    uint32_t rec[5] = {0, 0, 0, 0, 0};
    uint64_t unshared = 0;
    /* the verdicts first: the kept triangles */
    for (uint32_t t = 0; t < count; t += 3u) {
        const uint32_t j0 = (values[t] >> 2) - c->first - 2u;
        const uint32_t j1 = (values[t + 1u] >> 2) - c->first - 2u;
        const uint32_t j2 = (values[t + 2u] >> 2) - c->first - 2u;
        const uint32_t v0 = verdictOf(c, sc, j0, drawZ);
        const uint32_t v1 = j1 == j0 ? v0 : verdictOf(c, sc, j1, drawZ);
        const uint32_t v2 = j2 == j0 ? v0 : verdictOf(c, sc, j2, drawZ);
        kept += (v0 & v1 & v2 & 16u) != 0u ? 0u : 1u;
        /* the unshared form: a corner a value, the flat lanes with it at a
           provoking corner whose planes hold */
        unshared += 3u * (4u * 16u + 4u) +
                    ((values[t] & 3u) == 0u && (v0 & 20u) == 4u && planesOn ? 7u * 16u : 0u);
    }
    /* the dense records of the draw's vertices, one copy (the evaluation
       made them) */
    memcpy(block, c->dense + (size_t)v->lo * stride * 4u, (size_t)denseQw * 16u);
    const double tb1 = s_stageMs ? ico_thread_now_ms() : 0.0;
    const int mode0 = fegetround();
    if (mode0 != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    const uint32_t denseBase = (v->q0 - v->lo * stride) * 4u; /* + vid * stride * 4 */
    bool ok = true;
    for (uint32_t t = 0; t < count && ok; t += 3u) {
        bool culled = true;
        for (uint32_t k = 0; k < 3u; k++) {
            const uint32_t j = (values[t + k] >> 2) - c->first - 2u;
            culled = culled && (verdictOf(c, sc, j, drawZ) & 16u) != 0u;
        }
        /* a triangle every corner of which is VU_CULLED draws nothing (the
           first kept where none is, so the draw stays a draw) */
        if (culled && !(kept == 0u && t == 0u)) {
            continue;
        }
        for (uint32_t k = 0; k < 3u && ok; k++) {
            const uint32_t val = values[t + k];
            const uint32_t kick = val >> 2, corner = val & 3u;
            const uint32_t j = kick - c->first - 2u;
            const uint32_t ver = verdictOf(c, sc, j, drawZ);
            const uint32_t vid = j + corner;
            const uint32_t at = ver & 3u, beside = (ver >> 3) & 1u;
            const bool cul = (ver & 16u) != 0u;
            const bool later = !cul && chain && (c->tf[j] & RD_PLAIN_TF_LATER) != 0u;
            const uint32_t bits = c->vb[vid];
            /* the dense case (rd_plain_corner_record's): the vertex at its GS
               position, no side band, no wrap, no later bias */
            const bool dense =
                !cul && !later && beside == 0u &&
                (mode == ICO_VU_CLIP_NONE
                     ? (bits & VB_WRAP) == 0u
                     : (at == 1u || (at == 2u && ((bits & VB_GSOK) != 0u ||
                                                  (snapOn && (bits & VB_SNAP) != 0u)))));
            uint32_t value;
            if (dense) {
                value = denseBase + vid * stride * 4u;
            } else {
                const uint32_t slot = vid * 8u + at * 2u + beside;
                if (!later && sc->stamp[slot] == sc->now) {
                    value = sc->at[slot];
                    shared++;
                } else {
                    uint32_t w[12], qw = 0;
                    RdPlainTri tt;
                    triOf(c, j, &tt);
                    const int form = rd_plain_corner_record(&in, kick, corner, &c->vtx[j], &tt, ver,
                                                            drawZ, c->merge, w, &qw);
                    if (form == RD_PLAIN_REC_NONE) {
                        ok = false;
                        break;
                    }
                    rec[form - 1]++;
                    if (form == RD_PLAIN_REC_DENSE) {
                        value = denseBase + vid * stride * 4u;
                    } else {
                        if (sparseAt + qw > v->blockQw - count / 3u) {
                            ok = false;
                            break;
                        }
                        memcpy(block + (uint64_t)sparseAt * 16u, w, (size_t)qw * 16u);
                        value = (v->q0 + sparseAt) * 4u + (form != RD_PLAIN_REC_GS ? 1u : 0u);
                        sparseAt += qw;
                        written++;
                    }
                    if (!later) {
                        sc->stamp[slot] = sc->now;
                        sc->at[slot] = value;
                    }
                }
            }
            /* the provoking corner of a triangle whose planes hold: the
               vertex shader makes its planes from its three vertices' dense
               records (the anchor in the first one's flags) */
            if (k == 0u && corner == 0u && !cul && (ver & 4u) != 0u && planesOn) {
                const uint32_t qa = v->q0 + (j - v->lo) * stride;
                if (value == qa * 4u) {
                    value |= 2u;
                } else {
                    const uint32_t sAt = v->blockQw - count / 3u + slots;
                    const uint32_t sw[4] = {value, qa, 0u, 0u};
                    memcpy(block + (uint64_t)sAt * 16u, sw, 16);
                    value = (v->q0 + sAt) * 4u + 3u;
                    slots++;
                }
            }
            list[n++] = value;
        }
    }
    if (mode0 != FE_TONEAREST) {
        fesetround(mode0);
    }
    if (!ok) {
        snprintf(v->why, sizeof(v->why), "a corner outside the record forms or its room");
        return;
    }
    rec[RD_PLAIN_REC_DENSE - 1] += v->hi - v->lo + 1u;
    v->n = n;
    v->trisIn = count / 3u;
    v->written = written + (v->hi - v->lo + 1u);
    v->shared = n > v->written ? n - v->written : 0u;
    v->slots = slots;
    memcpy(v->rec, rec, sizeof(rec));
    v->bytes = ((uint64_t)denseQw + (sparseAt - denseQw) + slots) * 16u + (uint64_t)n * 4u;
    v->unshared = unshared;
    v->ok = true;
    (void)shared;
    if (s_stageMs) {
        const double tb2 = ico_thread_now_ms();
        s_stageMs[2] += tb1 - tb0;
        s_stageMs[3] += tb2 - tb1;
    }
}

/* a command's words, in round to nearest (the shader's), the caller's mode
   put back: its vertices with their dense records and bits, its triangles'
   flags; then its draws */
static void evaluate(PlainCmd *c, Scratch *sc)
{
    const double t0 = ico_thread_now_ms();
    const int mode = fegetround();
    if (mode != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    const uint32_t clip = c->cb.draw[2] & ICO_VU_CLIP_MASK;
    const RdPlainTriIn in = triIn(c);
    const bool chainPlane = (c->cb.rec[3] & ICO_VU_TRI_CHAIN) != 0u && c->cb.batch[2] != 0u;
    const uint32_t sw = c->stride * 4u;
    for (uint32_t id = 0; id < c->count; id++) {
        RdPlainVtx *v = &c->vtx[id];
        rd_plain_prelit_vertex(&c->cb, c->stream, c->streamQw, c->cb.rec[2] + id, clip, v);
        uint32_t w[12];
        (void)rd_plain_dense_record(&in, v, c->first + id, chainPlane, w);
        memcpy(c->dense + (size_t)id * sw, w, (size_t)sw * 4u);
        const bool xyOk =
            v->gx != INT32_MAX && v->gx != INT32_MIN && v->gy != INT32_MAX && v->gy != INT32_MIN;
        c->vb[id] =
            (((uint32_t)v->gx & 65535u) != (uint32_t)v->gx ||
                     ((uint32_t)v->gy & 65535u) != (uint32_t)v->gy
                 ? VB_WRAP
                 : 0u) |
            (v->h[3] > 0.0f && v->gz == INT32_MAX && v->clipf == 0u && xyOk ? VB_SNAP : 0u) |
            (v->gsOk != 0u ? VB_GSOK : 0u);
    }
    const double t1 = s_stageMs ? ico_thread_now_ms() : 0.0;
    for (uint32_t j = 0; j + 2u < c->count; j++) {
        c->tf[j] = rd_plain_tri_word(&in, c->cb.rec[2] + 2u + j, &c->vtx[j], &c->vtx[j + 1u],
                                     &c->vtx[j + 2u], &c->tl[j], NULL);
        /* the anchor in the triangle's first vertex's dense record */
        c->dense[(size_t)j * sw + 3u] |= ((c->tf[j] >> RD_PLAIN_TF_ANCHOR_SHIFT) & 3u) << 3;
    }
    if (mode != FE_TONEAREST) {
        fesetround(mode);
    }
    if (s_stageMs) {
        const double t2 = ico_thread_now_ms();
        s_stageMs[0] += t1 - t0;
        s_stageMs[1] += t2 - t1;
    }
    c->ok = true;
    for (uint32_t i = 0; i < c->nVar; i++) {
        buildInto(c, sc, s_pd.ring, &c->var[i], c->lists + c->var[i].listAt);
    }
    c->ms = ico_thread_now_ms() - t0;
}

/* a command's per-vertex and per-triangle arrays for count vertices */
static bool cmdArrays(PlainCmd *k, uint32_t count)
{
    const bool chainPlane = (k->cb.rec[3] & ICO_VU_TRI_CHAIN) != 0u && k->cb.batch[2] != 0u;
    k->stride = chainPlane ? 3u : 2u;
    return grow((void **)&k->vtx, &k->vtxCap, count, sizeof(*k->vtx)) &&
           grow((void **)&k->tf, &k->tfCap, count, sizeof(*k->tf)) &&
           grow((void **)&k->tl, &k->tlCap, count, sizeof(*k->tl)) &&
           grow((void **)&k->dense, &k->denseCap, count * k->stride * 4u, sizeof(*k->dense)) &&
           grow((void **)&k->vb, &k->vbCap, count, sizeof(*k->vb));
}

static void workerMain(void *arg)
{
    Scratch *sc = (Scratch *)arg;
    uint32_t seen = 0;
    for (;;) {
        ico_mutex_lock(s_pool.mu);
        while (!s_pool.quit && s_pool.gen == seen) {
            ico_cond_wait(s_pool.go, s_pool.mu);
        }
        if (s_pool.quit) {
            ico_mutex_unlock(s_pool.mu);
            return;
        }
        seen = s_pool.gen;
        const uint32_t n = s_pool.n;
        ico_mutex_unlock(s_pool.mu);
        for (;;) {
            const uint32_t i = __atomic_fetch_add(&s_pool.next, 1u, __ATOMIC_ACQ_REL);
            if (i >= n) {
                break;
            }
            evaluate(&s_pd.cmds[i], sc);
        }
        ico_mutex_lock(s_pool.mu);
        if (--s_pool.left == 0u) {
            ico_cond_broadcast(s_pool.done);
        }
        ico_mutex_unlock(s_pool.mu);
    }
}

/* the workers, made once (0: none, the render thread evaluates) */
static int workers(void)
{
    if (s_pd.workers >= 0) {
        return s_pd.workers;
    }
    int n = rd_plain_workers_for(ico_thread_cpu_count(), getenv("ICO_RD_PLAIN_WORKERS"));
    s_pool.mu = n > 0 ? ico_mutex_create() : NULL;
    s_pool.go = s_pool.mu ? ico_cond_create() : NULL;
    s_pool.done = s_pool.go ? ico_cond_create() : NULL;
    if (s_pool.done == NULL) {
        n = 0;
    }
    int made = 0;
    for (int i = 0; i < n; i++) {
        s_pool.thread[i] = ico_thread_create(workerMain, &s_pd.scratch[i]);
        if (s_pool.thread[i] == NULL) {
            break;
        }
        made++;
    }
    s_pool.count = made;
    s_pool.made = made > 0;
    s_pd.workers = made;
    rd__log("plain draw: the evaluation on %d worker thread%s (%d hardware threads%s)", made,
            made == 1 ? "" : "s", ico_thread_cpu_count(),
            made == 0 ? "; the render thread evaluates" : "");
    return made;
}

/* the workers' run joined (the render thread waits the rest), its counts
   taken */
static void joinAll(void)
{
    if (!s_pd.running) {
        return;
    }
    const double t0 = ico_thread_now_ms();
    if (s_pool.made) {
        ico_mutex_lock(s_pool.mu);
        while (s_pool.left != 0u) {
            ico_cond_wait(s_pool.done, s_pool.mu);
        }
        ico_mutex_unlock(s_pool.mu);
    }
    const double t1 = ico_thread_now_ms();
    s_pd.running = false;
    s_pd.waitMs += t1 - t0;
    s_pd.renderMs += t1 - t0;
    s_pd.wallMs += t1 - s_pd.startMs;
    for (uint32_t i = 0; i < s_pd.nCmd; i++) {
        s_pd.cpuMs += s_pd.cmds[i].ms;
        s_pd.evalVertices += s_pd.cmds[i].count;
    }
    s_pd.evalReplays++;
}

void rd__plain_replay_begin(void)
{
    joinAll();
    s_pd.nCmd = 0;
    s_pd.cmdReplay = g_rd.replayCounter;
    s_pd.cur = NULL;
    s_pd.ring = g_rd.ringMap[rd__ring_slot()];
}

/* a draw of the command reserved in the ring: false (nothing reserved)
   when it cannot be */
static bool reserve(PlainCmd *k, const RdPlainVarSpec *spec)
{
    if (k->nVar >= RD_PLAIN_VARS_MAX || spec->count < 3u || spec->count % 3u != 0u) {
        return false;
    }
    PlainVar *v = &k->var[k->nVar];
    memset(v, 0, sizeof(*v));
    v->first = spec->first;
    v->count = spec->count;
    v->drawZ = spec->drawZ;
    if (!rangeOf(k, k->values + spec->first, spec->count, &v->lo, &v->hi)) {
        return false;
    }
    const bool chainPlane = (k->cb.rec[3] & ICO_VU_TRI_CHAIN) != 0u && k->cb.batch[2] != 0u;
    v->blockQw = blockQwFor(spec->count, v->lo, v->hi, chainPlane ? 3u : 2u);
    const uint64_t bBytes = (uint64_t)v->blockQw * 16u;
    v->bOff = rd__ring_alloc(bBytes, 16);
    if (v->bOff == ~0ull || !rd__vu_ring_index(v->bOff, bBytes, &v->q0) ||
        ((uint64_t)v->q0 + v->blockQw) * 4u + 3u > maxIndexValue()) {
        return false;
    }
    v->listAt = k->listsUsed;
    k->listsUsed += spec->count;
    k->nVar++;
    return true;
}

/* ---------------------------------------------- the cost test's capture
 * (ICO_RD_PLAIN_CAPTURE=path, the tests: rd_plain_cost): the first
 * replay's commands, each its words and draws, for rd_plain_cost_file */
static FILE *s_capFile;
static int s_capState = -1; /* -1 not read, 0 off, 1 writing, 2 done */
static uint32_t s_capReplay;

#define RD_PLAIN_CAP_MAGIC "PLCAP1\0\0"
#define RD_PLAIN_CAP_CMD 0x31444D43u /* "CMD1" */

static void plainCapture(const PlainCmd *k, const RdPlainCmd *c)
{
    if (s_capState < 0) {
        s_capState = 0;
        const char *path = getenv("ICO_RD_PLAIN_CAPTURE");
        if (path != NULL && path[0] != '\0') {
            s_capFile = fopen(path, "wb");
            if (s_capFile != NULL && fwrite(RD_PLAIN_CAP_MAGIC, 8, 1, s_capFile) == 1) {
                s_capState = 1;
                s_capReplay = g_rd.replayCounter;
                rd__log("plain draw: the commands of replay %u captured into %s (the tests)",
                        s_capReplay, path);
            }
        }
    }
    if (s_capState != 1) {
        return;
    }
    if (g_rd.replayCounter != s_capReplay) {
        fclose(s_capFile);
        s_capFile = NULL;
        s_capState = 2;
        return;
    }
    if (k->nVar == 0u) {
        return;
    }
    uint32_t vFirst = UINT32_MAX, vEnd = 0;
    for (uint32_t i = 0; i < k->nVar; i++) {
        vFirst = k->var[i].first < vFirst ? k->var[i].first : vFirst;
        vEnd = k->var[i].first + k->var[i].count > vEnd ? k->var[i].first + k->var[i].count : vEnd;
    }
    const uint32_t head[12] = {RD_PLAIN_CAP_CMD,
                               k->count,
                               k->first,
                               k->streamQw,
                               k->markBytes,
                               k->markQw,
                               k->zeroWord,
                               k->merge ? 1u : 0u,
                               k->nVar,
                               vEnd - vFirst,
                               k->hasBones ? 1u : 0u,
                               0u};
    bool ok = fwrite(head, sizeof(head), 1, s_capFile) == 1 &&
              fwrite(&k->cb, sizeof(k->cb), 1, s_capFile) == 1 &&
              fwrite(&k->fr, sizeof(k->fr), 1, s_capFile) == 1;
    if (ok && k->hasBones) {
        ok = fwrite(k->bones, sizeof(k->bones), 1, s_capFile) == 1;
    }
    ok = ok && fwrite(k->stream, 16u, k->streamQw, s_capFile) == k->streamQw;
    if (ok && k->markBytes != 0u) {
        ok = fwrite(k->marks, 1u, k->markBytes, s_capFile) == k->markBytes;
    }
    ok = ok && fwrite(c->values + vFirst, 4u, vEnd - vFirst, s_capFile) == vEnd - vFirst;
    for (uint32_t i = 0; ok && i < k->nVar; i++) {
        const uint32_t v[3] = {k->var[i].first - vFirst, k->var[i].count, k->var[i].drawZ};
        ok = fwrite(v, sizeof(v), 1, s_capFile) == 1;
    }
    if (!ok) {
        fclose(s_capFile);
        s_capFile = NULL;
        s_capState = 2;
    }
}

bool rd__plain_cmd_add(const RdPlainCmd *c)
{
    const double t0 = ico_thread_now_ms();
    if (s_pd.running || c->count < 3u || c->cb == NULL || c->fr == NULL ||
        s_pd.cmdReplay != g_rd.replayCounter || s_pd.ring == NULL) {
        return false;
    }
    if (s_pd.nCmd == s_pd.capCmd) {
        const uint32_t cap = s_pd.capCmd ? 2u * s_pd.capCmd : 64u;
        PlainCmd *g = realloc(s_pd.cmds, (size_t)cap * sizeof(*g));
        if (g == NULL) {
            return false;
        }
        memset(g + s_pd.capCmd, 0, (size_t)(cap - s_pd.capCmd) * sizeof(*g));
        s_pd.cmds = g;
        s_pd.capCmd = cap;
    }
    PlainCmd *k = &s_pd.cmds[s_pd.nCmd];
    k->cb = *c->cb;
    if (!cmdArrays(k, c->count)) {
        return false;
    }
    k->stream = c->stream;
    k->streamQw = c->streamQw;
    k->marks = c->marks;
    k->markBytes = c->markBytes;
    k->markQw = c->markQw;
    k->key = c->key;
    k->cb = *c->cb;
    k->fr = *c->fr;
    k->hasBones = c->bones != NULL;
    if (k->hasBones) {
        memcpy(k->bones, c->bones, sizeof(k->bones));
    }
    k->zeroWord = c->zeroWord;
    k->first = c->first;
    k->count = c->count;
    k->values = c->values;
    k->merge = c->merge;
    snprintf(k->mesh, sizeof(k->mesh), "%s", c->mesh != NULL ? c->mesh : "?");
    k->ok = false;
    k->ms = 0.0;
    k->nVar = 0;
    k->listsUsed = 0;
    for (uint32_t i = 0; c->values != NULL && i < c->nVar; i++) {
        (void)reserve(k, &c->vars[i]);
    }
    if (!grow((void **)&k->lists, &k->listsCap, k->listsUsed, sizeof(*k->lists))) {
        k->nVar = 0;
    }
    plainCapture(k, c);
    s_pd.nCmd++;
    s_pd.renderMs += ico_thread_now_ms() - t0;
    return true;
}

void rd__plain_eval_start(void)
{
    if (s_pd.running || s_pd.nCmd == 0u) {
        return;
    }
    s_pd.startMs = ico_thread_now_ms();
    s_pd.running = true;
    if (workers() == 0) {
        /* no worker: the render thread evaluates now */
        for (uint32_t i = 0; i < s_pd.nCmd; i++) {
            evaluate(&s_pd.cmds[i], &s_pd.scratch[RD_PLAIN_WORKERS_MAX]);
        }
        s_pd.renderMs += ico_thread_now_ms() - s_pd.startMs;
        joinAll();
        return;
    }
    ico_mutex_lock(s_pool.mu);
    __atomic_store_n(&s_pool.next, 0u, __ATOMIC_RELEASE);
    s_pool.n = s_pd.nCmd;
    s_pool.left = (uint32_t)s_pool.count;
    s_pool.gen++;
    ico_cond_broadcast(s_pool.go);
    ico_mutex_unlock(s_pool.mu);
}

static PlainCmd *findCmd(const void *key)
{
    if (s_pd.cmdReplay != g_rd.replayCounter) {
        return NULL;
    }
    joinAll(); /* the draws need the words now */
    for (uint32_t i = 0; i < s_pd.nCmd; i++) {
        if (s_pd.cmds[i].key == key) {
            return &s_pd.cmds[i];
        }
    }
    return NULL;
}

static void countVar(const PlainCmd *k, const PlainVar *v)
{
    s_pd.draws++;
    if (s_pd.lastReplay != g_rd.replayCounter) {
        s_pd.lastReplay = g_rd.replayCounter;
        s_pd.replays++;
    }
    s_pd.trisIn += v->trisIn;
    s_pd.trisOut += v->n / 3u;
    s_pd.values += v->n;
    s_pd.corners += v->written;
    s_pd.shared += v->shared;
    s_pd.slots += v->slots;
    for (int i = 0; i < 5; i++) {
        s_pd.rec[i] += v->rec[i];
    }
    s_pd.bytes += v->bytes;
    s_pd.bytesUnshared += v->unshared;
    g_rdPerf.uploadStreamBytes += v->bytes;
    snprintf(s_pd.lastMesh, sizeof(s_pd.lastMesh), "%s", k->mesh);
    s_pd.lastFirst = k->first;
    s_pd.lastCount = k->count;
}

bool rd__plain_draw_find(const void *key, uint32_t first, uint32_t count, uint32_t drawZ,
                         const uint32_t **list, uint32_t *outCount)
{
    const double t0 = ico_thread_now_ms();
    PlainCmd *k = findCmd(key);
    bool found = false;
    for (uint32_t i = 0; k != NULL && k->ok && i < k->nVar && !found; i++) {
        PlainVar *v = &k->var[i];
        if (v->ok && v->first == first && v->count == count && v->drawZ == drawZ) {
            *list = k->lists + v->listAt;
            *outCount = v->n;
            countVar(k, v);
            found = true;
        }
    }
    s_pd.renderMs += ico_thread_now_ms() - t0;
    return found;
}

bool rd__plain_cmd_ready(const void *key)
{
    PlainCmd *k = findCmd(key);
    if (k == NULL || !k->ok) {
        return false;
    }
    s_pd.cur = k;
    return true;
}

bool rd__plain_cmd_set(const RdPlainCmd *c)
{
    /* a command the replay's start did not add: evaluated here, alone */
    if (s_pd.cmdReplay != g_rd.replayCounter) {
        rd__plain_replay_begin();
    }
    joinAll();
    RdPlainCmd one = *c;
    one.nVar = 0;
    if (!rd__plain_cmd_add(&one)) {
        return false;
    }
    const double t0 = ico_thread_now_ms();
    PlainCmd *k = &s_pd.cmds[s_pd.nCmd - 1u];
    evaluate(k, &s_pd.scratch[RD_PLAIN_WORKERS_MAX]);
    s_pd.renderMs += ico_thread_now_ms() - t0;
    s_pd.cpuMs += k->ms;
    s_pd.evalVertices += k->count;
    s_pd.cur = k;
    return true;
}

bool rd__plain_draw_take(uint32_t pass, int list)
{
    const uint32_t n = s_pd.taken++;
    if (s_pd.maxSet && n >= s_pd.max) {
        return false;
    }
    if (s_pd.maxSet && n + 1u == s_pd.max) {
        rd__log("plain draw: draw %u (the last ICO_RD_PLAIN_DRAW_MAX takes): replay %u, pass %u, "
                "list %d",
                n, g_rd.replayCounter, pass, list);
    }
    return true;
}

void rd__plain_draw_fallback(const char *why)
{
    s_pd.fallbacks++;
    if (s_pd.why[0] == '\0') {
        snprintf(s_pd.why, sizeof(s_pd.why), "%s", why);
    }
}

void rd__plain_draw_count(uint32_t count)
{
    s_pd.counted++;
    s_pd.countedValues += count;
    if (s_pd.lastReplay != g_rd.replayCounter) {
        s_pd.lastReplay = g_rd.replayCounter;
        s_pd.replays++;
    }
}

uint64_t rd__plain_ring_bytes(uint32_t indexCount)
{
    if (!rd_plain_draw_on()) {
        return 0;
    }
    /* a draw's reserve (blockQwFor: the dense records of at most count + 2
       vertices at three qwords, three qwords a value, a qword a triangle;
       the list), taken by the workers' draw and once more by one the render
       thread builds; a code 36 command's cut and kick draws take the range
       twice */
    const uint64_t one = ((uint64_t)indexCount * 7u + 6u) * 16u + (uint64_t)indexCount * 4u + 64u;
    return 4u * one;
}

bool rd__plain_draw_build(const uint32_t *values, uint32_t count, uint32_t drawZ, bool merge,
                          const uint32_t **list, uint32_t *outCount)
{
    const double t0 = ico_thread_now_ms();
    PlainCmd *k = s_pd.cur;
    bool ok = false;
    if (k != NULL && k->ok && values != NULL && count >= 3u && count % 3u == 0u &&
        s_pd.ring != NULL && k->fr.z[3] == 0.0f) {
        /* the draw's range of the command's list (values points into it) */
        PlainVar v;
        memset(&v, 0, sizeof(v));
        v.count = count;
        v.drawZ = drawZ;
        PlainCmd tmp = *k;
        tmp.values = values;
        tmp.merge = merge;
        v.first = 0;
        if (rangeOf(&tmp, values, count, &v.lo, &v.hi)) {
            const bool chainPlane = (k->cb.rec[3] & ICO_VU_TRI_CHAIN) != 0u && k->cb.batch[2] != 0u;
            v.blockQw = blockQwFor(count, v.lo, v.hi, chainPlane ? 3u : 2u);
            const uint64_t bBytes = (uint64_t)v.blockQw * 16u;
            v.bOff = rd__ring_alloc(bBytes, 16);
            Scratch *sc = &s_pd.scratch[RD_PLAIN_WORKERS_MAX];
            if (v.bOff != ~0ull && rd__vu_ring_index(v.bOff, bBytes, &v.q0) &&
                ((uint64_t)v.q0 + v.blockQw) * 4u + 3u <= maxIndexValue() &&
                grow((void **)&sc->list, &sc->listCap, count, sizeof(*sc->list))) {
                buildInto(&tmp, sc, g_rd.ringMap[rd__ring_slot()], &v, sc->list);
                ok = v.ok;
                if (ok) {
                    *list = sc->list;
                    *outCount = v.n;
                    countVar(k, &v);
                    s_pd.renderBuilt++;
                } else {
                    rd__plain_draw_fallback(v.why);
                }
            } else {
                rd__plain_draw_fallback("the ring full, or its corners past t5 or the index range");
            }
        } else {
            rd__plain_draw_fallback("an index value outside its command, or its vertices spread "
                                    "wider than its list");
        }
    } else {
        rd__plain_draw_fallback(k != NULL && k->fr.z[3] != 0.0f
                                    ? "positions off the GS grid (ICO_RD_VU_OFFGRID)"
                                    : "no command evaluated, or no list of whole triangles");
    }
    s_pd.renderMs += ico_thread_now_ms() - t0;
    return ok;
}

void rd__plain_draw_shutdown(void)
{
    joinAll();
    if (s_pool.made) {
        ico_mutex_lock(s_pool.mu);
        s_pool.quit = true;
        ico_cond_broadcast(s_pool.go);
        ico_mutex_unlock(s_pool.mu);
        for (int i = 0; i < s_pool.count; i++) {
            ico_thread_join(s_pool.thread[i]);
        }
    }
    if (s_pool.done) {
        ico_cond_destroy(s_pool.done);
    }
    if (s_pool.go) {
        ico_cond_destroy(s_pool.go);
    }
    if (s_pool.mu) {
        ico_mutex_destroy(s_pool.mu);
    }
    memset(&s_pool, 0, sizeof(s_pool));
    s_pd.workers = -1;
    for (uint32_t i = 0; i < s_pd.capCmd; i++) {
        free(s_pd.cmds[i].vtx);
        free(s_pd.cmds[i].tf);
        free(s_pd.cmds[i].tl);
        free(s_pd.cmds[i].dense);
        free(s_pd.cmds[i].vb);
        free(s_pd.cmds[i].lists);
    }
    free(s_pd.cmds);
    s_pd.cmds = NULL;
    s_pd.nCmd = s_pd.capCmd = 0;
    s_pd.cur = NULL;
    for (int i = 0; i <= RD_PLAIN_WORKERS_MAX; i++) {
        scratchFree(&s_pd.scratch[i]);
    }
}

int rd_plain_draw_stats_text(char *out, size_t cap)
{
    const int m = rd_plain_draw_mode();
    if (m == RD_PLAIN_DRAW_OFF) {
        if (cap > 0) {
            out[0] = '\0';
        }
        return 0;
    }
    if (m == RD_PLAIN_DRAW_COUNT) {
        return snprintf(out, cap,
                        "plain draw: counted: %llu draws of the record's prelit meshes over %llu "
                        "replays through the record: %llu triangles submitted, %llu index values "
                        "(vertex invocations at most), %u varying bytes a vertex",
                        (unsigned long long)s_pd.counted, (unsigned long long)s_pd.replays,
                        (unsigned long long)(s_pd.countedValues / 3u),
                        (unsigned long long)s_pd.countedValues, RD_PLAIN_VARYING_BYTES);
    }
    return snprintf(
        out, cap,
        "plain draw: on: %llu draws of the record's prelit meshes over %llu replays "
        "from the CPU's corners: %llu triangles submitted of %llu (%llu left out, "
        "every corner culled, their corners not evaluated), %llu index values "
        "(vertex invocations at most), %llu corners written and %llu shared through "
        "the list, %llu triangle qwords (%llu bytes with the lists, %llu in the "
        "unshared form), %u varying "
        "bytes a vertex; %llu draws kept on the record path%s%s%s; the evaluation: "
        "%llu vertices over %llu replays on %d workers, %.2f ms wall and %.2f ms CPU "
        "a replay; the render thread %.2f ms a replay (%.2f waiting for the "
        "workers); records: %llu dense, %llu GS of their own, %llu clipped, %llu "
        "culled, %llu later; %llu draws built on the render thread",
        (unsigned long long)s_pd.draws, (unsigned long long)s_pd.replays,
        (unsigned long long)s_pd.trisOut, (unsigned long long)s_pd.trisIn,
        (unsigned long long)(s_pd.trisIn - s_pd.trisOut), (unsigned long long)s_pd.values,
        (unsigned long long)s_pd.corners, (unsigned long long)s_pd.shared,
        (unsigned long long)s_pd.slots, (unsigned long long)s_pd.bytes,
        (unsigned long long)s_pd.bytesUnshared, RD_PLAIN_VARYING_BYTES,
        (unsigned long long)s_pd.fallbacks, s_pd.why[0] ? " (the first: " : "", s_pd.why,
        s_pd.why[0] ? ")" : "", (unsigned long long)s_pd.evalVertices,
        (unsigned long long)s_pd.evalReplays, s_pd.workers < 0 ? 0 : s_pd.workers,
        s_pd.evalReplays ? s_pd.wallMs / (double)s_pd.evalReplays : 0.0,
        s_pd.evalReplays ? s_pd.cpuMs / (double)s_pd.evalReplays : 0.0,
        s_pd.replays ? s_pd.renderMs / (double)s_pd.replays : 0.0,
        s_pd.replays ? s_pd.waitMs / (double)s_pd.replays : 0.0,
        (unsigned long long)s_pd.rec[RD_PLAIN_REC_DENSE - 1],
        (unsigned long long)s_pd.rec[RD_PLAIN_REC_GS - 1],
        (unsigned long long)s_pd.rec[RD_PLAIN_REC_CLIP - 1],
        (unsigned long long)s_pd.rec[RD_PLAIN_REC_CULLED - 1],
        (unsigned long long)s_pd.rec[RD_PLAIN_REC_LATER - 1], (unsigned long long)s_pd.renderBuilt);
}

/* ------------------------------------------------------------ the cost test */

static bool readAll(FILE *f, void *p, size_t size, size_t n)
{
    return n == 0u || fread(p, size, n, f) == n;
}

bool rd_plain_cost_file(const char *path, uint32_t repeats, RdPlainCostResult *out, char *why,
                        size_t cap)
{
    memset(out, 0, sizeof(*out));
    FILE *f = fopen(path, "rb");
    char magic[8];
    if (f == NULL || fread(magic, 8, 1, f) != 1 || memcmp(magic, RD_PLAIN_CAP_MAGIC, 8) != 0) {
        snprintf(why, cap, "%s: not a capture", path);
        if (f) {
            fclose(f);
        }
        return false;
    }
    PlainCmd *cmds = NULL;
    uint32_t n = 0, capN = 0;
    uint64_t ringQw = 0;
    bool ok = true;
    for (;;) {
        uint32_t head[12];
        if (fread(head, sizeof(head), 1, f) != 1) {
            break;
        }
        if (head[0] != RD_PLAIN_CAP_CMD || head[1] < 3u || head[8] > RD_PLAIN_VARS_MAX) {
            ok = false;
            break;
        }
        if (n == capN) {
            capN = capN ? 2u * capN : 64u;
            PlainCmd *g = realloc(cmds, (size_t)capN * sizeof(*g));
            if (g == NULL) {
                ok = false;
                break;
            }
            cmds = g;
        }
        PlainCmd *k = &cmds[n];
        memset(k, 0, sizeof(*k));
        n++;
        k->count = head[1];
        k->first = head[2];
        k->streamQw = head[3];
        k->markBytes = head[4];
        k->markQw = head[5];
        k->zeroWord = head[6];
        k->merge = head[7] != 0u;
        k->nVar = head[8];
        const uint32_t nValues = head[9];
        k->hasBones = head[10] != 0u;
        uint32_t (*stream)[4] = malloc((size_t)k->streamQw * 16u + 16u);
        uint8_t *marks = malloc((size_t)k->markBytes + 1u);
        uint32_t *values = malloc((size_t)nValues * 4u + 4u);
        k->stream = (const uint32_t (*)[4])stream;
        k->marks = k->markBytes ? marks : NULL;
        k->values = values;
        k->lists = malloc((size_t)nValues * k->nVar * 4u + 4u);
        if (stream == NULL || marks == NULL || values == NULL || k->lists == NULL ||
            !readAll(f, &k->cb, sizeof(k->cb), 1) || !readAll(f, &k->fr, sizeof(k->fr), 1) ||
            (k->hasBones && !readAll(f, k->bones, sizeof(k->bones), 1)) ||
            !readAll(f, stream, 16u, k->streamQw) || !readAll(f, marks, 1u, k->markBytes) ||
            !readAll(f, values, 4u, nValues)) {
            ok = false;
            break;
        }
        if (!cmdArrays(k, k->count)) {
            ok = false;
            break;
        }
        const bool chainPlane = k->stride == 3u;
        for (uint32_t i = 0; i < k->nVar && ok; i++) {
            uint32_t v[3];
            if (!readAll(f, v, sizeof(v), 1) || v[0] + v[1] > nValues) {
                ok = false;
                break;
            }
            PlainVar *pv = &k->var[i];
            memset(pv, 0, sizeof(*pv));
            pv->first = v[0];
            pv->count = v[1];
            pv->drawZ = v[2];
            if (!rangeOf(k, values + v[0], v[1], &pv->lo, &pv->hi)) {
                pv->count = 0; /* not built (as reserve refuses it) */
                continue;
            }
            pv->blockQw = blockQwFor(v[1], pv->lo, pv->hi, chainPlane ? 3u : 2u);
            pv->bOff = ringQw * 16u;
            pv->q0 = (uint32_t)ringQw;
            ringQw += pv->blockQw;
            pv->listAt = i * nValues;
        }
        out->vertices += k->count;
        out->triangles += k->count - 2u;
        out->commands++;
    }
    fclose(f);
    uint8_t *ring = ok ? malloc((size_t)ringQw * 16u + 16u) : NULL;
    if (!ok || ring == NULL) {
        snprintf(why, cap, "%s: a command could not be read or held", path);
    } else {
        Scratch sc;
        memset(&sc, 0, sizeof(sc));
        double stage[4] = {0, 0, 0, 0};
        uint8_t *savedRing = s_pd.ring;
        s_pd.ring = ring;
        s_stageMs = stage;
        const double t0 = ico_thread_now_ms();
        for (uint32_t r = 0; r < repeats; r++) {
            for (uint32_t i = 0; i < n; i++) {
                PlainCmd *k = &cmds[i];
                uint32_t nv = k->nVar;
                /* the draws whose range was refused are left out */
                PlainVar keep[RD_PLAIN_VARS_MAX];
                uint32_t m = 0;
                for (uint32_t j = 0; j < nv; j++) {
                    if (k->var[j].count != 0u) {
                        keep[m++] = k->var[j];
                    }
                }
                memcpy(k->var, keep, (size_t)m * sizeof(keep[0]));
                k->nVar = m;
                evaluate(k, &sc);
            }
        }
        const double t1 = ico_thread_now_ms();
        s_stageMs = NULL;
        s_pd.ring = savedRing;
        scratchFree(&sc);
        out->totalMs = (t1 - t0) / (double)(repeats ? repeats : 1u);
        for (int i = 0; i < 4; i++) {
            out->ms[i] = stage[i] / (double)(repeats ? repeats : 1u);
        }
        for (uint32_t i = 0; i < n; i++) {
            for (uint32_t j = 0; j < cmds[i].nVar; j++) {
                out->kept += cmds[i].var[j].ok ? cmds[i].var[j].n / 3u : 0u;
                out->values += cmds[i].var[j].ok ? cmds[i].var[j].n : 0u;
                out->draws += 1u;
                out->failed += cmds[i].var[j].ok ? 0u : 1u;
            }
        }
    }
    free(ring);
    for (uint32_t i = 0; i < n; i++) {
        free((void *)cmds[i].stream);
        free((void *)cmds[i].marks);
        free((void *)cmds[i].values);
        free(cmds[i].vtx);
        free(cmds[i].tf);
        free(cmds[i].tl);
        free(cmds[i].dense);
        free(cmds[i].vb);
        free(cmds[i].lists);
    }
    free(cmds);
    return ok && ring != NULL;
}
