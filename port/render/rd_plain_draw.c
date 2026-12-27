/* rd_plain_draw.c: the plain path's draw behind the tests' ICO_RD_PLAIN_DRAW
 * (rd_plain_draw.h says what it does). */
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ico_thread.h"
#include "rd_internal.h"
#include "rd_plain_corner.h"
#include "rd_plain_cpu.h"
#include "rd_plain_draw.h"
#include "rd_plain_eval.h"
#include "rd_plain_rule.h" /* rd_plain_verdict, the positions */
#include "rd_plain_tri.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

/* rd_replay_vu.c: a ring range's first qword in t5 */
bool rd__vu_ring_index(uint64_t off, uint64_t size, uint32_t *out);

/* the list position of a triangle's provoking value (its flat planes):
   0, or 2 on a device that takes flat outputs from the last corner (file
   end) */
static uint32_t planesCorner(void);

/* ------------------------------------------------------------- the state */

/* the bits of a value's verdict byte (PlainVar.ver): at | exact << 2 |
   beside << 3 | culled << 4 (verdictOf), then */
#define VER_DENSE 32u  /* the corner is its vertex's dense record */
#define VER_PLANES 64u /* a triangle's provoking value whose planes hold */
#define VER_KEPT 128u  /* its triangle goes into the list */

/* a draw the workers build: its range of the command's list, its flags, the
   ring it is written to and what came of it.  Phase A (prepVar) decides its
   values' verdicts, the vertices its kept triangles use (their dense
   records' places: rank) and its list's length n; between the phases its
   list's place in the replay's list block is fixed (lOff, assignLists);
   phase B (writeVar) writes its records and its list there */
typedef struct PlainVar {
    uint32_t first, count, drawZ;
    uint64_t bOff; /* the block (dense, other records, triangle qwords) */
    uint32_t q0, blockQw, lo, hi;
    uint32_t verAt, rankAt; /* its bytes in the command's ver, its prefix in rank */
    uint32_t n, kept, denseN;
    uint64_t lOff; /* its list in the ring */
    bool aOk, ok;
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
    uint32_t bones[240][4];      /* the cost test's own copy */
    const uint32_t (*bonesP)[4]; /* the card bits (the ring's, fixed in a replay; NULL none) */
    bool hasBones;
    const uint32_t (*stream)[4];
    uint32_t streamQw;
    const uint8_t *marks;
    uint32_t markBytes, markQw;
    uint32_t zeroWord, first, count;
    const uint32_t *values;
    bool merge;
    char mesh[24];
    /* its vertices as structure of arrays (rd_plain_prelit_soa: soaMem,
       soaCap elements an array); a triangle's flags word and slot C's
       lanes (rd_plain_tri_words_soa); the dense records' qwords (2, 3
       under a chain plane) */
    RdPlainSoa soa;
    void *soaMem;
    uint32_t soaCap;
    uint32_t *tf, *tl;
    uint32_t tfCap, tlCap, stride;
    PlainVar var[RD_PLAIN_VARS_MAX];
    uint32_t nVar;
    uint8_t *ver; /* the draws' values' verdict bytes */
    uint32_t *rank;
    uint32_t verCap, rankCap;
    double ms; /* its evaluation's time */
    bool ok;
    bool drawn; /* a draw of it took the plain path this replay */
} PlainCmd;

/* a builder's tables, one a worker and one the render thread's (stamped a
   draw): a shared corner's value by its vertex, position code and side
   band, a triangle's verdict, a vertex marked */
typedef struct Scratch {
    uint32_t *list, listCap; /* the render thread's own builds' list */
    uint32_t *at, *stamp, atCap;
    uint32_t *ver, *verStamp, *dStamp, verCap;
    uint32_t now;
    /* what this thread did: its own CPU ms in the job (its wall ms where
       the host gives no thread time), the commands and vertices it
       evaluated, the core it last ran on and every core it was seen on
       (bit c, c < 64) */
    double cpuMs;
    uint64_t commands, vertices;
    int core;
    uint64_t cores;
} Scratch;

/* The workers: count threads that take the replay's commands one at a time
   through phase A (nextA), then, once the last has finished it and fixed
   the lists' places (assignLists), through phase B (nextB), then report
   (left) */
typedef struct Pool {
    bool made;
    int count;
    IcoThread *thread[RD_PLAIN_WORKERS_MAX];
    IcoMutex *mu;
    IcoCond *go, *goB, *done;
    uint32_t gen, genB; /* under mu */
    bool quit;          /* under mu */
    uint32_t leftA, left;
    uint32_t nextA, nextB; /* atomic */
    uint32_t n;            /* the commands handed out */
    double endMs;          /* the last worker's end of the run (under mu) */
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
    /* the replay's list block in the ring (every draw's list, one after the
       other in command order) */
    uint64_t listOff;
    uint32_t listCap, listUsed;
    bool running; /* handed to the workers, not yet joined */
    double startMs;
    PlainCmd *cur; /* the command the render thread's own builds are of */
    Scratch scratch[RD_PLAIN_WORKERS_MAX + 1];
    /* counts over the process */
    uint64_t draws, replays, trisIn, trisOut, values, corners, shared, slots, bytes, bytesUnshared,
        fallbacks, counted, countedValues, renderBuilt;
    uint64_t rec[5];
    /* the evaluation: vertices, the workers' wall and CPU ms; the render
       thread's own ms in the plain path by part: adding the commands,
       finding the draws' builds, waiting for the workers, its own builds,
       holding and drawing the runs (rd_replay_vu.c, rd__plain_note_ms) */
    uint64_t evalVertices, evalReplays, evalCommands;
    double wallMs, cpuMs, waitMs, addMs, findMs, buildMs, runMs;
    /* refusals by reason (RD_PLAIN_NO_*): draws kept on the record path;
       commands not handed to the workers and their draws; commands
       evaluated none of whose draws took the plain path, their vertices */
    uint64_t refused[RD_PLAIN_NO_N], cmdRefused[RD_PLAIN_NO_N], cmdRefusedDraws;
    uint64_t wasted, wastedVertices;
    uint32_t lastReplay;
    uint32_t taken; /* draws asked to take (ICO_RD_PLAIN_DRAW_MAX) */
    char why[96];
} s_pd = {.mode = -1, .workers = -1};

static Pool s_pool;

const char *rd__plain_refusal_name(int reason)
{
    static const char *const n[RD_PLAIN_NO_N] = {"the index compaction's lists",
                                                 "the loss bisect's window",
                                                 "the start-up pipelines being gathered",
                                                 "past ICO_RD_PLAIN_DRAW_MAX",
                                                 "the skin check",
                                                 "the programs' own vertex shaders",
                                                 "no CPU index list",
                                                 "a fused scissor pair",
                                                 "a pipeline of plain_corner_vs not had",
                                                 "its command not evaluated",
                                                 "its build failed",
                                                 "a start-up self-test's replay"};
    return reason >= 0 && reason < RD_PLAIN_NO_N ? n[reason] : "?";
}

/* "a name N, ..." of the non-zero counts c[], or "none" */
static int reasonsText(char *out, size_t cap, const uint64_t c[RD_PLAIN_NO_N])
{
    int w = 0;
    for (int i = 0; i < RD_PLAIN_NO_N; i++) {
        if (c[i] != 0u && (size_t)w < cap) {
            w += snprintf(out + w, cap - (size_t)w, "%s%s %llu", w ? ", " : "",
                          rd__plain_refusal_name(i), (unsigned long long)c[i]);
        }
    }
    if (w == 0 && cap > 0) {
        w = snprintf(out, cap, "none");
    }
    return w;
}

/* the calling worker's time stamp for its job: its thread CPU ms, else the
   wall clock's */
static double jobClock(bool *thread)
{
    const double t = rd_plain_cpu_thread_ms();
    *thread = t >= 0.0;
    return t >= 0.0 ? t : ico_thread_now_ms();
}

/* the calling thread's core seen into sc */
static void noteCore(Scratch *sc)
{
    const int c = rd_plain_cpu_now();
    sc->core = c;
    if (c >= 0 && c < 64) {
        sc->cores |= 1ull << c;
    }
}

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
    const RdPlainTriIn in = {&c->cb,      &c->fr,   c->bonesP,    c->stream, c->streamQw,
                             c->zeroWord, c->marks, c->markBytes, c->markQw};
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

/* verdictOf, with the two common words decided inline (as rd_plain_verdict
   decides them): region mode's EXACT rule and clip mode none, neither
   hidden (at 1, exact the rule's, culled by the chain plane's PAST alone) */
static inline uint32_t verdictFast(const PlainCmd *c, Scratch *sc, uint32_t j, uint32_t drawZ,
                                   uint32_t mode, bool pastCull)
{
    const uint32_t f = c->tf[j];
    const uint32_t past = pastCull && (f & RD_PLAIN_TF_PAST) != 0u ? 16u : 0u;
    if (mode == ICO_VU_CLIP_REGION &&
        (f & (RD_PLAIN_TF_HIDDEN | RD_PLAIN_TF_RULE_MASK)) == RD_PLAIN_RULE_EXACT) {
        return 1u | 4u | past;
    }
    if (mode == ICO_VU_CLIP_NONE && (f & RD_PLAIN_TF_HIDDEN) == 0u) {
        return 1u | ((f & RD_PLAIN_TF_EXACT) != 0u ? 4u : 0u) | past;
    }
    return verdictOf(c, sc, j, drawZ);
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

/* the stages' times (rd_plain_cost: one thread; NULL else): the vertices,
   the triangles' flags, the verdicts, the records and lists */
static double *s_stageMs;
/* the cost test's counts: vertices through the four-lane loop (and the
   lanes past the commands' ends), triangles' flags four at a time and by
   rd_plain_tri_word */
static uint64_t s_costVec, s_costPad, s_costTri4, s_costTri1;

/* a triangle's words as rd_plain_corner's callers take them */
static void triOf(const PlainCmd *c, uint32_t j, RdPlainTri *t)
{
    memset(t, 0, sizeof(*t));
    t->a[0] = c->tf[j];
    t->c[0] = c->tl[j] & 255u;
    t->c[1] = c->tl[j] >> 8;
    t->ticks = c->cb.tri[2] != 0xFFFFFFFFu;
}

/* Phase A of a draw: its values' verdict bytes into ver[0 .. count), the
   vertices its kept triangles' dense corners and planes use marked and
   ranked (rank[0 .. range], a prefix count: vertex lo + i's dense record
   at rank[i] when rank[i + 1] > rank[i]), its list's length */
static void prepVar(const PlainCmd *c, Scratch *sc, PlainVar *v, uint8_t *ver, uint32_t *rank)
{
    const double t0 = s_stageMs ? ico_thread_now_ms() : 0.0;
    v->aOk = false;
    const uint32_t *values = c->values + v->first;
    const uint32_t count = v->count, drawZ = v->drawZ;
    if (!scratchFor(sc, c->count)) {
        snprintf(v->why, sizeof(v->why), "no memory for its tables");
        return;
    }
    const uint32_t rule = c->cb.rec[3];
    const uint32_t mode = rule & ICO_VU_CLIP_MASK;
    const bool chain = (rule & ICO_VU_TRI_CHAIN) != 0u;
    const bool snapOn = (drawZ & ICO_VU_EXTENDED) != 0u;
    const bool planesOn = c->fr.vp[0] != 0.0f;
    const uint32_t pk = planesCorner();
    const uint32_t kicks = c->count - 2u, base = c->first + 2u;
    const bool pastCull = chain && c->cb.batch[2] != 0u;
    const uint32_t *vf = c->soa.vf;
    uint32_t kept = 0, lo = UINT32_MAX, hi = 0;
    uint64_t unshared = 0;
    /* one pass: every value's verdict, its triangle kept or not, the
       vertices the kept triangles' dense corners and planes take marked */
    for (uint32_t t = 0; t < count; t += 3u) {
        uint32_t vv[3], jj[3], all = 16u;
        /* the three values of one kick (a strip's triangle): one verdict */
        const uint32_t kv = values[t] >> 2;
        const bool oneKick = (values[t + 1u] >> 2) == kv && (values[t + 2u] >> 2) == kv &&
                             kv >= base && kv - base < kicks;
        const uint32_t w1 = oneKick ? verdictFast(c, sc, kv - base, drawZ, mode, pastCull) : 0u;
        if (oneKick && (w1 & 16u) != 0u && (values[t] & 3u) <= 2u && (values[t + 1u] & 3u) <= 2u &&
            (values[t + 2u] & 3u) <= 2u) {
            /* a culled triangle of one kick: no corner of it is kept, so
               none is dense, carries planes or is marked (the bytes the
               general pass gives it: the verdict, VER_KEPT not set) */
            const uint32_t j = kv - base;
            ver[t] = ver[t + 1u] = ver[t + 2u] = (uint8_t)w1;
            lo = j < lo ? j : lo;
            hi = j + 2u > hi ? j + 2u : hi;
            unshared += 3u * (4u * 16u + 4u);
            continue;
        }
        for (uint32_t k = 0; k < 3u; k++) {
            const uint32_t val = values[t + k];
            const uint32_t j = (val >> 2) - base, corner = val & 3u;
            if (corner > 2u || (val >> 2) < base || j >= kicks) {
                snprintf(v->why, sizeof(v->why), "an index value outside its command");
                return;
            }
            uint32_t w = oneKick ? w1 : verdictOf(c, sc, j, drawZ);
            const uint32_t at = w & 3u, vid = j + corner;
            const bool cul = (w & 16u) != 0u;
            const bool later = !cul && chain && (c->tf[j] & RD_PLAIN_TF_LATER) != 0u;
            const uint32_t bits = vf[vid];
            /* rd_plain_corner_record's dense case: the vertex at its GS
               position, no side band, no wrap, no later bias */
            const bool dense =
                !cul && !later && (w & 8u) == 0u &&
                (mode == ICO_VU_CLIP_NONE
                     ? (bits & RD_PLAIN_VF_WRAP) == 0u
                     : (at == 1u || (at == 2u && ((bits & RD_PLAIN_VF_GSOK) != 0u ||
                                                  (snapOn && (bits & RD_PLAIN_VF_SNAP) != 0u)))));
            w |= dense ? VER_DENSE : 0u;
            /* the provoking corner's value carries the planes (k == corner:
               the triangle's own corner pk, as the lists give it) */
            if (k == pk && corner == pk && !cul && (w & 4u) != 0u && planesOn) {
                w |= VER_PLANES;
            }
            vv[k] = w;
            jj[k] = j;
            all &= w;
            lo = j < lo ? j : lo;
            hi = j + 2u > hi ? j + 2u : hi;
        }
        const bool keep = (all & 16u) == 0u;
        kept += keep ? 1u : 0u;
        for (uint32_t k = 0; k < 3u; k++) {
            ver[t + k] = (uint8_t)(vv[k] | (keep ? VER_KEPT : 0u));
            if (keep && (vv[k] & VER_DENSE) != 0u) {
                sc->dStamp[jj[k] + (values[t + k] & 3u)] = sc->now;
            }
        }
        if (keep && (vv[pk] & VER_PLANES) != 0u) {
            sc->dStamp[jj[pk]] = sc->dStamp[jj[pk] + 1u] = sc->dStamp[jj[pk] + 2u] = sc->now;
        }
        unshared += 3u * (4u * 16u + 4u) + ((vv[pk] & VER_PLANES) != 0u ? 7u * 16u : 0u);
    }
    if (count == 0u || hi - lo + 1u > count + 2u) {
        snprintf(v->why, sizeof(v->why), "its vertices spread wider than its list");
        return;
    }
    if (kept == 0u) {
        /* a draw of culled triangles alone keeps its first (so the draw
           stays a draw) */
        ver[0] |= VER_KEPT;
        ver[1] |= VER_KEPT;
        ver[2] |= VER_KEPT;
    }
    v->lo = lo;
    v->hi = hi;
    const uint32_t range = hi - lo + 1u;
    uint32_t r = 0;
    for (uint32_t i = 0; i < range; i++) {
        rank[i] = r;
        r += sc->dStamp[lo + i] == sc->now ? 1u : 0u;
    }
    rank[range] = r;
    v->denseN = r;
    v->kept = kept;
    v->n = kept != 0u ? 3u * kept : 3u;
    v->unshared = unshared;
    v->aOk = true;
    if (s_stageMs) {
        s_stageMs[2] += ico_thread_now_ms() - t0;
    }
}

/* Phase B of a draw: its dense records (the ranked vertices', in rank
   order), its other records and its list (at list) from phase A's bytes */
static void writeVar(const PlainCmd *c, Scratch *sc, uint8_t *ring, PlainVar *v, const uint8_t *ver,
                     const uint32_t *rank, uint32_t *list)
{
    const double t0 = s_stageMs ? ico_thread_now_ms() : 0.0;
    v->ok = false;
    if (!v->aOk || !scratchFor(sc, c->count)) {
        return;
    }
    const uint32_t *values = c->values + v->first;
    const uint32_t count = v->count, drawZ = v->drawZ;
    const uint32_t stride = c->stride, sw = stride * 4u;
    const RdPlainTriIn in = triIn(c);
    uint8_t *block = ring + v->bOff;
    const uint32_t range = v->hi - v->lo + 1u;
    /* the dense records of the vertices phase A ranked, from the arrays */
    const RdPlainSoa *sa = &c->soa;
    const bool chainPlane = stride == 3u;
    const bool ownDist = chainPlane && (c->first != c->cb.rec[2] || sa->dist == NULL);
    for (uint32_t i = 0; i < range; i++) {
        if (rank[i + 1u] == rank[i]) {
            continue;
        }
        const uint32_t id = v->lo + i;
        uint32_t w[12];
        w[0] = (uint32_t)sa->gx[id];
        w[1] = (uint32_t)sa->gy[id];
        w[2] = (uint32_t)sa->gz[id];
        /* the distance qword's bit; its first triangle's anchor */
        w[3] = (chainPlane ? 4u : 0u) |
               (id + 2u < c->count ? ((c->tf[id] >> RD_PLAIN_TF_ANCHOR_SHIFT) & 3u) << 3 : 0u);
        memcpy(&w[4], &sa->s[id], 4);
        memcpy(&w[5], &sa->t[id], 4);
        memcpy(&w[6], &sa->q[id], 4);
        w[7] = sa->rgba[id];
        if (chainPlane) {
            const float d = ownDist ? rd_plain_plane_distance(&in, c->first + id) : sa->dist[id];
            memcpy(&w[8], &d, 4);
            w[9] = w[10] = w[11] = 0u;
        }
        memcpy(block + (uint64_t)rank[i] * stride * 16u, w, (size_t)sw * 4u);
    }
    const uint32_t denseQw = v->denseN * stride;
    const uint32_t q0 = v->q0;
    const uint32_t slotsAt = v->blockQw - count / 3u;
    uint32_t sparseAt = denseQw, n = 0, written = 0, slots = 0;
    uint32_t rec[5] = {0, 0, 0, 0, 0};
    const int mode0 = fegetround();
    if (mode0 != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    bool ok = true;
    RdPlainTri tt;
    RdPlainVtx v3[3];
    uint32_t triJ = UINT32_MAX;
    for (uint32_t t = 0; t < count && ok; t += 3u) {
        if ((ver[t] & VER_KEPT) == 0u) {
            continue;
        }
        for (uint32_t k = 0; k < 3u; k++) {
            const uint32_t val = values[t + k];
            const uint32_t w = ver[t + k];
            const uint32_t kick = val >> 2, corner = val & 3u;
            const uint32_t j = kick - c->first - 2u;
            const uint32_t vid = j + corner;
            uint32_t value;
            if ((w & VER_DENSE) != 0u) {
                value = (q0 + rank[vid - v->lo] * stride) * 4u;
            } else {
                const bool later = (w & 16u) == 0u && (c->cb.rec[3] & ICO_VU_TRI_CHAIN) != 0u &&
                                   (c->tf[j] & RD_PLAIN_TF_LATER) != 0u;
                const uint32_t slot = vid * 8u + (w & 3u) * 2u + ((w >> 3) & 1u);
                if (!later && sc->stamp[slot] == sc->now) {
                    value = sc->at[slot];
                } else {
                    uint32_t rw[12], qw = 0;
                    if (j != triJ) {
                        /* the triangle's words and corners, once for its
                           corners of their own */
                        triOf(c, j, &tt);
                        rd_plain_soa_get(sa, j, &v3[0]);
                        rd_plain_soa_get(sa, j + 1u, &v3[1]);
                        rd_plain_soa_get(sa, j + 2u, &v3[2]);
                        triJ = j;
                    }
                    const int form = rd_plain_corner_record(&in, kick, corner, v3, &tt, w & 31u,
                                                            drawZ, c->merge, rw, &qw);
                    if (form == RD_PLAIN_REC_NONE || form == RD_PLAIN_REC_DENSE ||
                        sparseAt + qw > slotsAt) {
                        ok = false; /* dense corners are phase A's: none comes here */
                        break;
                    }
                    rec[form - 1]++;
                    memcpy(block + (uint64_t)sparseAt * 16u, rw, (size_t)qw * 16u);
                    value = (q0 + sparseAt) * 4u + (form != RD_PLAIN_REC_GS ? 1u : 0u);
                    sparseAt += qw;
                    written++;
                    if (!later) {
                        sc->stamp[slot] = sc->now;
                        sc->at[slot] = value;
                    }
                }
            }
            if ((w & VER_PLANES) != 0u) {
                /* the vertex shader makes the planes from the triangle's three
                   dense records (ranked one after the other: phase A marked
                   them) */
                const uint32_t qa = q0 + rank[j - v->lo] * stride;
                if (value == qa * 4u) {
                    value |= 2u;
                } else {
                    const uint32_t sw4[4] = {value, qa, 0u, 0u};
                    memcpy(block + (uint64_t)(slotsAt + slots) * 16u, sw4, 16);
                    value = (q0 + slotsAt + slots) * 4u + 3u;
                    slots++;
                }
            }
            list[n++] = value;
        }
    }
    if (mode0 != FE_TONEAREST) {
        fesetround(mode0);
    }
    if (!ok || n != v->n) {
        snprintf(v->why, sizeof(v->why), "a corner outside the record forms or its room");
        return;
    }
    rec[RD_PLAIN_REC_DENSE - 1] += v->denseN;
    v->trisIn = count / 3u;
    v->written = written + v->denseN;
    v->shared = n > v->written ? n - v->written : 0u;
    v->slots = slots;
    memcpy(v->rec, rec, sizeof(rec));
    v->bytes = ((uint64_t)sparseAt + slots) * 16u + (uint64_t)n * 4u;
    v->ok = true;
    if (s_stageMs) {
        s_stageMs[3] += ico_thread_now_ms() - t0;
    }
}

/* a command's per-vertex arrays (one block, each array on a 64-byte line,
   RD_PLAIN_SOA_CAP elements) and per-triangle ones for count vertices; the
   distance array only under a chain plane */
static bool cmdArrays(PlainCmd *k, uint32_t count)
{
    const bool chainPlane = (k->cb.rec[3] & ICO_VU_TRI_CHAIN) != 0u && k->cb.batch[2] != 0u;
    k->stride = chainPlane ? 3u : 2u;
    const uint32_t cap = (RD_PLAIN_SOA_CAP(count) + 15u) & ~15u;
    if (cap > k->soaCap) {
        void *m = realloc(k->soaMem, (size_t)cap * 4u * RD_PLAIN_SOA_ARRAYS + 64u);
        if (m == NULL) {
            return false;
        }
        k->soaMem = m;
        k->soaCap = cap;
    }
    uint8_t *p = (uint8_t *)(((uintptr_t)k->soaMem + 63u) & ~(uintptr_t)63u);
    const size_t a = (size_t)k->soaCap * 4u;
    float *const fl[10] = {(float *)(void *)(p + 0 * a), (float *)(void *)(p + 1 * a),
                           (float *)(void *)(p + 2 * a), (float *)(void *)(p + 3 * a),
                           (float *)(void *)(p + 4 * a), (float *)(void *)(p + 5 * a),
                           (float *)(void *)(p + 6 * a), (float *)(void *)(p + 7 * a),
                           (float *)(void *)(p + 8 * a), (float *)(void *)(p + 9 * a)};
    k->soa = (RdPlainSoa){fl[0],
                          fl[1],
                          fl[2],
                          fl[3],
                          fl[4],
                          fl[5],
                          fl[6],
                          fl[7],
                          fl[8],
                          chainPlane ? fl[9] : NULL,
                          (int32_t *)(void *)(p + 10 * a),
                          (int32_t *)(void *)(p + 11 * a),
                          (int32_t *)(void *)(p + 12 * a),
                          (uint32_t *)(void *)(p + 13 * a),
                          (uint32_t *)(void *)(p + 14 * a)};
    return grow((void **)&k->tf, &k->tfCap, count, sizeof(*k->tf)) &&
           grow((void **)&k->tl, &k->tlCap, count, sizeof(*k->tl));
}

/* Phase A of a command, in round to nearest (the shader's), the caller's
   mode put back: its vertices with their dense records and bits, its
   triangles' flags, every draw's prepVar */
static void prepCmd(PlainCmd *c, Scratch *sc)
{
    const double t0 = ico_thread_now_ms();
    const int mode = fegetround();
    if (mode != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    const uint32_t clip = c->cb.draw[2] & ICO_VU_CLIP_MASK;
    const RdPlainTriIn in = triIn(c);
    /* the vertices four lanes at a time into the arrays (the same words as
       rd_plain_prelit_vertex), then the triangles' flags four at a time
       from them (rd_plain_tri_word's); the dense records are phase B's,
       from the arrays */
    rd_plain_prelit_soa(&c->cb, c->stream, c->streamQw, c->cb.rec[2], c->count, clip, &c->soa);
    const double t1 = s_stageMs ? ico_thread_now_ms() : 0.0;
    uint64_t one = 0;
    rd_plain_tri_words_soa(&in, &c->soa, c->cb.rec[2] + 2u, c->count - 2u, c->tf, c->tl, &one);
    if (s_stageMs) {
        s_costVec += c->count;
        s_costPad += (4u - c->count % 4u) % 4u;
        s_costTri1 += one;
        s_costTri4 += c->count - 2u - one;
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
    sc->commands++;
    sc->vertices += c->count;
    for (uint32_t i = 0; i < c->nVar; i++) {
        PlainVar *v = &c->var[i];
        prepVar(c, sc, v, c->ver + v->verAt, c->rank + v->rankAt);
    }
    c->ms = ico_thread_now_ms() - t0;
}

/* Phase B of a command: every draw's records and list (writeVar) into the
   ring at its place */
static void writeCmd(PlainCmd *c, Scratch *sc, uint8_t *ring)
{
    const double t0 = ico_thread_now_ms();
    for (uint32_t i = 0; i < c->nVar; i++) {
        PlainVar *v = &c->var[i];
        if (v->aOk && v->lOff != ~0ull) {
            writeVar(c, sc, ring, v, c->ver + v->verAt, c->rank + v->rankAt,
                     (uint32_t *)(ring + v->lOff));
        }
    }
    c->ms += ico_thread_now_ms() - t0;
}

/* between the phases: every draw's list its place in the list block, one
   after the other in command order (the run joins consecutive draws whose
   lists touch) */
static void assignLists(PlainCmd *cmds, uint32_t n, uint64_t base, uint32_t cap)
{
    uint32_t used = 0;
    for (uint32_t i = 0; i < n; i++) {
        for (uint32_t j = 0; j < cmds[i].nVar; j++) {
            PlainVar *v = &cmds[i].var[j];
            if (v->aOk && used + v->n <= cap) {
                v->lOff = base + (uint64_t)used * 4u;
                used += v->n;
            } else {
                v->lOff = ~0ull;
            }
        }
    }
    s_pd.listUsed = used;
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
        bool thread = false;
        const double c0 = jobClock(&thread);
        noteCore(sc);
        for (;;) {
            const uint32_t i = __atomic_fetch_add(&s_pool.nextA, 1u, __ATOMIC_ACQ_REL);
            if (i >= n) {
                break;
            }
            prepCmd(&s_pd.cmds[i], sc);
        }
        /* the barrier: the last of phase A fixes the lists' places */
        ico_mutex_lock(s_pool.mu);
        if (--s_pool.leftA == 0u) {
            assignLists(s_pd.cmds, n, s_pd.listOff, s_pd.listCap);
            s_pool.genB = seen;
            ico_cond_broadcast(s_pool.goB);
        } else {
            while (s_pool.genB != seen) {
                ico_cond_wait(s_pool.goB, s_pool.mu);
            }
        }
        ico_mutex_unlock(s_pool.mu);
        for (;;) {
            const uint32_t i = __atomic_fetch_add(&s_pool.nextB, 1u, __ATOMIC_ACQ_REL);
            if (i >= n) {
                break;
            }
            writeCmd(&s_pd.cmds[i], sc, s_pd.ring);
        }
        noteCore(sc);
        sc->cpuMs += jobClock(&thread) - c0;
        ico_mutex_lock(s_pool.mu);
        if (--s_pool.left == 0u) {
            s_pool.endMs = ico_thread_now_ms();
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
    s_pool.goB = s_pool.go ? ico_cond_create() : NULL;
    s_pool.done = s_pool.goB ? ico_cond_create() : NULL;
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
    /* the wall: the run's start to its last worker's end (not to this join,
       which waits for the first draw that needs the words) */
    const double end = s_pool.made ? s_pool.endMs : t1;
    s_pd.wallMs += end > s_pd.startMs ? end - s_pd.startMs : 0.0;
    for (uint32_t i = 0; i < s_pd.nCmd; i++) {
        s_pd.cpuMs += s_pd.cmds[i].ms;
        s_pd.evalVertices += s_pd.cmds[i].count;
    }
    s_pd.evalCommands += s_pd.nCmd;
    s_pd.evalReplays++;
}

void rd__plain_replay_begin(void)
{
    joinAll();
    for (uint32_t i = 0; i < s_pd.nCmd; i++) {
        if (s_pd.cmds[i].ok && !s_pd.cmds[i].drawn) {
            s_pd.wasted++;
            s_pd.wastedVertices += s_pd.cmds[i].count;
        }
    }
    s_pd.nCmd = 0;
    s_pd.cmdReplay = g_rd.replayCounter;
    s_pd.cur = NULL;
    s_pd.ring = g_rd.ringMap[rd__ring_slot()];
    s_pd.listOff = ~0ull;
    s_pd.listCap = s_pd.listUsed = 0;
}

void rd__plain_ring_moved(void)
{
    if (s_pd.cmdReplay != g_rd.replayCounter) {
        return;
    }
    joinAll(); /* the workers write into the old ring */
    for (uint32_t i = 0; i < s_pd.nCmd; i++) {
        s_pd.cmds[i].nVar = 0; /* its draws left: the render thread's own builds */
    }
    s_pd.listOff = ~0ull;
    s_pd.listCap = 0;
}

/* a draw of the command reserved in the ring: false (nothing reserved)
   when it cannot be */
/* where the reserves come from: the ring (rd__ring_alloc, its t5 place),
   or the cost test's own memory */
typedef struct RingAlloc {
    uint64_t (*alloc)(void *ctx, uint64_t bytes);
    bool (*index)(void *ctx, uint64_t off, uint64_t bytes, uint32_t *qw);
    void *ctx;
} RingAlloc;

static uint64_t ringAlloc(void *ctx, uint64_t bytes)
{
    (void)ctx;
    return rd__ring_alloc(bytes, 16);
}

static bool ringIndexOf(void *ctx, uint64_t off, uint64_t bytes, uint32_t *qw)
{
    (void)ctx;
    return rd__vu_ring_index(off, bytes, qw);
}

static RingAlloc s_ringAlloc = {ringAlloc, ringIndexOf, NULL};

static bool reserve(PlainCmd *k, const RdPlainVarSpec *spec, uint32_t *verUsed, uint32_t *rankUsed,
                    const RingAlloc *ra)
{
    if (k->nVar >= RD_PLAIN_VARS_MAX || spec->count < 3u || spec->count % 3u != 0u) {
        return false;
    }
    PlainVar *v = &k->var[k->nVar];
    memset(v, 0, sizeof(*v));
    v->first = spec->first;
    v->count = spec->count;
    v->drawZ = spec->drawZ;
    v->lOff = ~0ull;
    /* the room by a bound (phase A finds the vertices and checks the
       values): the dense records of at most count + 2 vertices */
    v->blockQw = blockQwFor(spec->count, 0u, spec->count + 1u, k->stride);
    const uint64_t bBytes = (uint64_t)v->blockQw * 16u;
    v->bOff = ra->alloc(ra->ctx, bBytes);
    if (v->bOff == ~0ull || !ra->index(ra->ctx, v->bOff, bBytes, &v->q0) ||
        ((uint64_t)v->q0 + v->blockQw) * 4u + 3u > maxIndexValue()) {
        return false;
    }
    v->verAt = *verUsed;
    *verUsed += spec->count;
    v->rankAt = *rankUsed;
    *rankUsed += spec->count + 3u;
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
        ok = fwrite(k->bonesP, 16u, 240u, s_capFile) == 240u;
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

/* command k from c: its inputs (VuCB and FrameCB copied; stream, marks,
   card bits and index list by pointer), its draws reserved through ra; the
   values its lists may take into *listCap */
static bool fillCmd(PlainCmd *k, const RdPlainCmd *c, const RingAlloc *ra, uint32_t *listCap)
{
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
    k->fr = *c->fr;
    k->bonesP = c->bones;
    k->hasBones = c->bones != NULL;
    k->zeroWord = c->zeroWord;
    k->first = c->first;
    k->count = c->count;
    k->values = c->values;
    k->merge = c->merge;
    k->mesh[0] = '\0';
    if (c->mesh != NULL) {
        strncat(k->mesh, c->mesh, sizeof(k->mesh) - 1u);
    }
    k->ok = false;
    k->drawn = false;
    k->ms = 0.0;
    k->nVar = 0;
    uint32_t verUsed = 0, rankUsed = 0;
    for (uint32_t i = 0; c->values != NULL && i < c->nVar; i++) {
        (void)reserve(k, &c->vars[i], &verUsed, &rankUsed, ra);
    }
    if (!grow((void **)&k->ver, &k->verCap, verUsed, sizeof(*k->ver)) ||
        !grow((void **)&k->rank, &k->rankCap, rankUsed, sizeof(*k->rank))) {
        k->nVar = 0;
    }
    for (uint32_t i = 0; i < k->nVar; i++) {
        *listCap += k->var[i].count;
    }
    return true;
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
    if (!fillCmd(k, c, &s_ringAlloc, &s_pd.listCap)) {
        return false;
    }
    plainCapture(k, c);
    s_pd.nCmd++;
    s_pd.addMs += ico_thread_now_ms() - t0;
    return true;
}

void rd__plain_eval_start(void)
{
    if (s_pd.running || s_pd.nCmd == 0u) {
        return;
    }
    const double t0 = ico_thread_now_ms();
    /* the replay's list block: every draw's list at most */
    s_pd.listOff = s_pd.listCap ? rd__ring_alloc((uint64_t)s_pd.listCap * 4u, 16) : ~0ull;
    if (s_pd.listOff == ~0ull) {
        s_pd.listCap = 0;
    }
    s_pd.startMs = t0;
    s_pd.running = true;
    if (workers() == 0) {
        /* no worker: the render thread evaluates now (its time the
           evaluation's, not the adding's) */
        Scratch *sc = &s_pd.scratch[RD_PLAIN_WORKERS_MAX];
        bool thread = false;
        const double c0 = jobClock(&thread);
        noteCore(sc);
        for (uint32_t i = 0; i < s_pd.nCmd; i++) {
            prepCmd(&s_pd.cmds[i], sc);
        }
        assignLists(s_pd.cmds, s_pd.nCmd, s_pd.listOff, s_pd.listCap);
        for (uint32_t i = 0; i < s_pd.nCmd; i++) {
            writeCmd(&s_pd.cmds[i], sc, s_pd.ring);
        }
        sc->cpuMs += jobClock(&thread) - c0;
        joinAll();
        return;
    }
    ico_mutex_lock(s_pool.mu);
    __atomic_store_n(&s_pool.nextA, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_pool.nextB, 0u, __ATOMIC_RELEASE);
    s_pool.n = s_pd.nCmd;
    s_pool.leftA = (uint32_t)s_pool.count;
    s_pool.left = (uint32_t)s_pool.count;
    s_pool.gen++;
    ico_cond_broadcast(s_pool.go);
    ico_mutex_unlock(s_pool.mu);
    s_pd.addMs += ico_thread_now_ms() - t0;
}

/* the command key among cmds[0 .. n) (a short walk from the last found,
   *at: the draws come in the commands' order) */
static PlainCmd *findIn(PlainCmd *cmds, uint32_t n, const void *key, uint32_t *at)
{
    for (uint32_t m = 0; m < n; m++) {
        const uint32_t i = (*at + m) % n;
        if (cmds[i].key == key) {
            *at = i;
            return &cmds[i];
        }
    }
    return NULL;
}

/* the replay's command key */
static PlainCmd *findCmd(const void *key)
{
    if (s_pd.cmdReplay != g_rd.replayCounter) {
        return NULL;
    }
    joinAll(); /* the draws need the words now */
    static uint32_t s_at;
    return findIn(s_pd.cmds, s_pd.nCmd, key, &s_at);
}

static void countVar(const PlainVar *v)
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
}

bool rd__plain_draw_find(const void *key, uint32_t first, uint32_t count, uint32_t drawZ,
                         uint64_t *lOff, uint32_t *outCount)
{
    const double t0 = ico_thread_now_ms();
    PlainCmd *k = findCmd(key);
    bool found = false;
    for (uint32_t i = 0; k != NULL && k->ok && i < k->nVar && !found; i++) {
        PlainVar *v = &k->var[i];
        if (v->ok && v->first == first && v->count == count && v->drawZ == drawZ) {
            *lOff = v->lOff;
            *outCount = v->n;
            countVar(v);
            k->drawn = true;
            found = true;
        }
    }
    s_pd.findMs += ico_thread_now_ms() - t0;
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
    prepCmd(k, &s_pd.scratch[RD_PLAIN_WORKERS_MAX]);
    s_pd.buildMs += ico_thread_now_ms() - t0;
    s_pd.cpuMs += k->ms;
    s_pd.evalVertices += k->count;
    s_pd.cur = k;
    return true;
}

void rd__plain_note_ms(double ms)
{
    s_pd.runMs += ms;
}

bool rd__plain_draw_take(uint32_t pass, int list)
{
    const uint32_t n = s_pd.taken++;
    if (s_pd.maxSet && n >= s_pd.max) {
        s_pd.refused[RD_PLAIN_NO_MAX]++;
        return false;
    }
    if (s_pd.maxSet && n + 1u == s_pd.max) {
        rd__log("plain draw: draw %u (the last ICO_RD_PLAIN_DRAW_MAX takes): replay %u, pass %u, "
                "list %d",
                n, g_rd.replayCounter, pass, list);
    }
    return true;
}

void rd__plain_draw_fallback(int reason, const char *why)
{
    s_pd.fallbacks++;
    s_pd.refused[reason >= 0 && reason < RD_PLAIN_NO_N ? reason : RD_PLAIN_NO_BUILD]++;
    if (s_pd.why[0] == '\0') {
        snprintf(s_pd.why, sizeof(s_pd.why), "%s",
                 why != NULL ? why : rd__plain_refusal_name(reason));
    }
}

void rd__plain_draw_refuse(int reason)
{
    s_pd.refused[reason >= 0 && reason < RD_PLAIN_NO_N ? reason : RD_PLAIN_NO_BUILD]++;
}

void rd__plain_cmd_refuse(int reason, uint32_t draws)
{
    s_pd.cmdRefused[reason >= 0 && reason < RD_PLAIN_NO_N ? reason : RD_PLAIN_NO_BUILD]++;
    s_pd.cmdRefusedDraws += draws;
}

bool rd__plain_cmd_takes(void)
{
    return !s_pd.maxSet || s_pd.taken < s_pd.max;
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
       its list in the list block), taken by the workers' draw and once more
       by one the render thread builds; a code 36 command's cut and kick
       draws take the range twice */
    const uint64_t one = ((uint64_t)indexCount * 9u + 16u) * 16u + (uint64_t)indexCount * 4u + 64u;
    return 4u * one;
}

bool rd__plain_draw_build(const uint32_t *values, uint32_t count, uint32_t drawZ, bool merge,
                          uint64_t *lOff, uint32_t *outCount)
{
    const double t0 = ico_thread_now_ms();
    PlainCmd *k = s_pd.cur;
    Scratch *sc = &s_pd.scratch[RD_PLAIN_WORKERS_MAX];
    bool ok = false;
    if (k != NULL && k->ok && values != NULL && count >= 3u && count % 3u == 0u &&
        s_pd.ring != NULL && k->fr.z[3] == 0.0f) {
        /* the draw's range of the command's list (values points into it) */
        PlainVar v;
        memset(&v, 0, sizeof(v));
        v.count = count;
        v.drawZ = drawZ;
        PlainCmd *tmp = malloc(sizeof(*tmp));
        if (tmp != NULL) {
            *tmp = *k;
            tmp->values = values;
            tmp->merge = merge;
        }
        uint8_t *ver = malloc((size_t)count + 1u);
        uint32_t *rank = NULL;
        if (tmp != NULL && ver != NULL && rangeOf(tmp, values, count, &v.lo, &v.hi) &&
            (rank = malloc((size_t)(v.hi - v.lo + 2u) * 4u)) != NULL) {
            v.blockQw = blockQwFor(count, v.lo, v.hi, k->stride);
            const uint64_t bBytes = (uint64_t)v.blockQw * 16u;
            v.bOff = rd__ring_alloc(bBytes, 16);
            const uint64_t lo = v.bOff == ~0ull ? ~0ull : rd__ring_alloc((uint64_t)count * 4u, 16);
            if (lo != ~0ull && rd__vu_ring_index(v.bOff, bBytes, &v.q0) &&
                ((uint64_t)v.q0 + v.blockQw) * 4u + 3u <= maxIndexValue()) {
                prepVar(tmp, sc, &v, ver, rank);
                writeVar(tmp, sc, g_rd.ringMap[rd__ring_slot()], &v, ver, rank,
                         (uint32_t *)(g_rd.ringMap[rd__ring_slot()] + lo));
                ok = v.ok;
                if (ok) {
                    *lOff = lo;
                    *outCount = v.n;
                    countVar(&v);
                    k->drawn = true;
                    s_pd.renderBuilt++;
                } else {
                    rd__plain_draw_fallback(RD_PLAIN_NO_BUILD, v.why[0] ? v.why : NULL);
                }
            } else {
                rd__plain_draw_fallback(RD_PLAIN_NO_BUILD,
                                        "the ring full, or its corners past t5 or the index range");
            }
        } else {
            rd__plain_draw_fallback(RD_PLAIN_NO_BUILD, "an index value outside its command, or its "
                                                       "vertices spread wider than its list");
        }
        free(rank);
        free(ver);
        free(tmp);
    } else {
        rd__plain_draw_fallback(RD_PLAIN_NO_BUILD,
                                k != NULL && k->fr.z[3] != 0.0f
                                    ? "positions off the GS grid (ICO_RD_VU_OFFGRID)"
                                    : "no command evaluated, or no list of whole triangles");
    }
    s_pd.buildMs += ico_thread_now_ms() - t0;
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
    if (s_pool.goB) {
        ico_cond_destroy(s_pool.goB);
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
        free(s_pd.cmds[i].soaMem);
        free(s_pd.cmds[i].tf);
        free(s_pd.cmds[i].tl);
        free(s_pd.cmds[i].ver);
        free(s_pd.cmds[i].rank);
    }
    free(s_pd.cmds);
    s_pd.cmds = NULL;
    s_pd.nCmd = s_pd.capCmd = 0;
    s_pd.cur = NULL;
    for (int i = 0; i <= RD_PLAIN_WORKERS_MAX; i++) {
        scratchFree(&s_pd.scratch[i]);
    }
}

/* the workers' part of the line: each thread's core (the last seen, and
   every one seen), that core's clock now, its CPU ms a replay that
   evaluated and its vertices; the render thread's own evaluations last */
static int workersText(char *out, size_t cap, double er)
{
    int w = 0;
    const int nw = s_pd.workers < 0 ? 0 : s_pd.workers;
    for (int i = 0; i <= RD_PLAIN_WORKERS_MAX && (size_t)w < cap; i++) {
        if (i >= nw && i != RD_PLAIN_WORKERS_MAX) {
            continue;
        }
        const Scratch *sc = &s_pd.scratch[i];
        if (i == RD_PLAIN_WORKERS_MAX && sc->commands == 0u) {
            continue;
        }
        char seen[160];
        int sw = 0;
        seen[0] = '\0';
        for (int c = 0; c < 64 && sw < (int)sizeof(seen) - 8; c++) {
            if ((sc->cores >> c) & 1u) {
                sw += snprintf(seen + sw, sizeof(seen) - (size_t)sw, "%s%d", sw ? " " : "", c);
            }
        }
        const int mhz = rd_plain_cpu_mhz(sc->core);
        char clk[24];
        if (mhz > 0) {
            snprintf(clk, sizeof(clk), "%d MHz", mhz);
        } else {
            snprintf(clk, sizeof(clk), "clock unknown");
        }
        char who[24], core[16];
        if (i == RD_PLAIN_WORKERS_MAX) {
            snprintf(who, sizeof(who), "the render thread");
        } else {
            snprintf(who, sizeof(who), "worker %d", i);
        }
        if (sc->core >= 0) {
            snprintf(core, sizeof(core), "%d", sc->core);
        } else {
            snprintf(core, sizeof(core), "unknown");
        }
        w += snprintf(out + w, cap - (size_t)w,
                      "%s%s: core %s at %s (seen on %s), %.2f ms %s a replay that evaluated, "
                      "%llu vertices of %llu commands",
                      w ? "; " : "", who, core, clk, seen[0] ? seen : "unknown", sc->cpuMs / er,
                      rd_plain_cpu_thread_ms() >= 0.0 ? "CPU" : "wall",
                      (unsigned long long)sc->vertices, (unsigned long long)sc->commands);
    }
    if (w == 0 && cap > 0) {
        w = snprintf(out, cap, "none");
    }
    return w;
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
    /* each figure a replay by its own divisor: a replay that drew (took a
       plain draw), or a replay that evaluated (handed commands to the
       workers) */
    const double dr = s_pd.replays ? (double)s_pd.replays : 1.0;
    const double er = s_pd.evalReplays ? (double)s_pd.evalReplays : 1.0;
    char refused[512], notHanded[512], work[1024];
    reasonsText(refused, sizeof(refused), s_pd.refused);
    reasonsText(notHanded, sizeof(notHanded), s_pd.cmdRefused);
    workersText(work, sizeof(work), er);
    uint64_t notHandedN = 0, refusedN = 0;
    for (int i = 0; i < RD_PLAIN_NO_N; i++) {
        notHandedN += s_pd.cmdRefused[i];
        refusedN += s_pd.refused[i];
    }
    return snprintf(
        out, cap,
        "plain draw: on: %llu draws of the record's prelit meshes over %llu replays "
        "from the CPU's corners: %llu triangles submitted of %llu (%llu left out, "
        "every corner culled, their corners not evaluated), %llu index values "
        "(vertex invocations at most), %llu corners written and %llu shared through "
        "the list, %llu triangle qwords (%llu bytes with the lists, %llu in the "
        "unshared form), %u varying "
        "bytes a vertex; %llu draws kept on the record path (by reason: %s)%s%s%s; "
        "commands not handed to the workers %llu with %llu draws (by reason: %s); the "
        "evaluation: %llu vertices of %llu commands over %llu replays that evaluated on %d "
        "workers, %.2f ms wall (the start to the last worker's end) and %.2f ms CPU a "
        "replay that evaluated; commands evaluated none of whose draws took the plain path "
        "%llu (%llu vertices); records: %llu dense, %llu GS of their own, %llu clipped, %llu "
        "culled, %llu later; %llu draws built on the render thread; the render thread's "
        "parts: adding the commands %.2f ms and waiting for the workers %.2f a replay that "
        "evaluated (%llu), finding the draws %.2f, its own builds %.2f and the runs %.2f a "
        "replay that drew (%llu); the threads: %s",
        (unsigned long long)s_pd.draws, (unsigned long long)s_pd.replays,
        (unsigned long long)s_pd.trisOut, (unsigned long long)s_pd.trisIn,
        (unsigned long long)(s_pd.trisIn - s_pd.trisOut), (unsigned long long)s_pd.values,
        (unsigned long long)s_pd.corners, (unsigned long long)s_pd.shared,
        (unsigned long long)s_pd.slots, (unsigned long long)s_pd.bytes,
        (unsigned long long)s_pd.bytesUnshared, RD_PLAIN_VARYING_BYTES,
        (unsigned long long)refusedN, refused,
        s_pd.why[0] ? " (the first build or pipeline refusal: " : "", s_pd.why,
        s_pd.why[0] ? ")" : "", (unsigned long long)notHandedN,
        (unsigned long long)s_pd.cmdRefusedDraws, notHanded, (unsigned long long)s_pd.evalVertices,
        (unsigned long long)s_pd.evalCommands, (unsigned long long)s_pd.evalReplays,
        s_pd.workers < 0 ? 0 : s_pd.workers, s_pd.wallMs / er, s_pd.cpuMs / er,
        (unsigned long long)s_pd.wasted, (unsigned long long)s_pd.wastedVertices,
        (unsigned long long)s_pd.rec[RD_PLAIN_REC_DENSE - 1],
        (unsigned long long)s_pd.rec[RD_PLAIN_REC_GS - 1],
        (unsigned long long)s_pd.rec[RD_PLAIN_REC_CLIP - 1],
        (unsigned long long)s_pd.rec[RD_PLAIN_REC_CULLED - 1],
        (unsigned long long)s_pd.rec[RD_PLAIN_REC_LATER - 1], (unsigned long long)s_pd.renderBuilt,
        s_pd.addMs / er, s_pd.waitMs / er, (unsigned long long)s_pd.evalReplays, s_pd.findMs / dr,
        s_pd.buildMs / dr, s_pd.runMs / dr, (unsigned long long)s_pd.replays, work);
}

/* ------------------------------------------------------------ the cost test */

static bool readAll(FILE *f, void *p, size_t size, size_t n)
{
    return n == 0u || fread(p, size, n, f) == n;
}

/* the cost test's ring: its own memory, bump-allocated */
typedef struct CostRing {
    uint64_t used, cap;
} CostRing;

static uint64_t costAlloc(void *ctx, uint64_t bytes)
{
    CostRing *r = (CostRing *)ctx;
    const uint64_t at = (r->used + 15u) / 16u * 16u;
    if (at + bytes > r->cap) {
        return ~0ull;
    }
    r->used = at + bytes;
    return at;
}

static bool costIndex(void *ctx, uint64_t off, uint64_t bytes, uint32_t *qw)
{
    (void)ctx;
    (void)bytes;
    *qw = (uint32_t)(off / 16u);
    return true;
}

/* one captured command's inputs */
typedef struct CostIn {
    IcoVuCB cb;
    IcoFrameCB fr;
    uint32_t bones[240][4];
    uint32_t (*stream)[4];
    uint8_t *marks;
    uint32_t *values;
    RdPlainVarSpec vars[RD_PLAIN_VARS_MAX];
    bool hasBones;
    RdPlainCmd c;
} CostIn;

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
    CostIn *ins = NULL;
    uint32_t n = 0, capN = 0;
    uint64_t ringBytes = 0;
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
            CostIn *g = realloc(ins, (size_t)capN * sizeof(*g));
            if (g == NULL) {
                ok = false;
                break;
            }
            ins = g;
        }
        CostIn *ci = &ins[n];
        memset(ci, 0, sizeof(*ci));
        n++;
        RdPlainCmd *c = &ci->c;
        c->count = head[1];
        c->first = head[2];
        c->streamQw = head[3];
        c->markBytes = head[4];
        c->markQw = head[5];
        c->zeroWord = head[6];
        c->merge = head[7] != 0u;
        c->nVar = head[8];
        const uint32_t nValues = head[9];
        const bool hasBones = head[10] != 0u;
        ci->stream = malloc((size_t)c->streamQw * 16u + 16u);
        ci->marks = malloc((size_t)c->markBytes + 1u);
        ci->values = malloc((size_t)nValues * 4u + 4u);
        if (ci->stream == NULL || ci->marks == NULL || ci->values == NULL ||
            !readAll(f, &ci->cb, sizeof(ci->cb), 1) || !readAll(f, &ci->fr, sizeof(ci->fr), 1) ||
            (hasBones && !readAll(f, ci->bones, sizeof(ci->bones), 1)) ||
            !readAll(f, ci->stream, 16u, c->streamQw) || !readAll(f, ci->marks, 1u, c->markBytes) ||
            !readAll(f, ci->values, 4u, nValues)) {
            ok = false;
            break;
        }
        for (uint32_t i = 0; i < c->nVar; i++) {
            uint32_t v[3];
            if (!readAll(f, v, sizeof(v), 1) || v[0] + v[1] > nValues) {
                ok = false;
                break;
            }
            ci->vars[i] = (RdPlainVarSpec){v[0], v[1], v[2]};
            ringBytes += ((uint64_t)v[1] * 9u + 16u) * 16u + (uint64_t)v[1] * 4u + 64u;
        }
        ci->hasBones = hasBones;
        out->vertices += c->count;
        out->triangles += c->count - 2u;
        out->commands++;
    }
    fclose(f);
    /* the inputs' pointers once every command is read (the array moved as
       it grew) */
    for (uint32_t i = 0; ok && i < n; i++) {
        CostIn *ci = &ins[i];
        RdPlainCmd *c = &ci->c;
        c->key = ci;
        c->cb = &ci->cb;
        c->fr = &ci->fr;
        c->bones = ci->hasBones ? (const uint32_t (*)[4])ci->bones : NULL;
        c->stream = (const uint32_t (*)[4])ci->stream;
        c->marks = c->markBytes ? ci->marks : NULL;
        c->values = ci->values;
        c->vars = ci->vars;
    }
    fprintf(stderr, "rd_plain_cost: %s: %u commands read%s\n", path, n, ok ? "" : " (refused)");
    PlainCmd *cmds = ok ? calloc(n ? n : 1u, sizeof(*cmds)) : NULL;
    uint8_t *ring = ok ? malloc((size_t)ringBytes + 64u) : NULL;
    if (!ok || ring == NULL || cmds == NULL) {
        snprintf(why, cap, "%s: a command could not be read or held", path);
        ok = false;
    } else {
        Scratch sc;
        memset(&sc, 0, sizeof(sc));
        double stage[4] = {0, 0, 0, 0};
        double addMs = 0, assignMs = 0, findMs = 0, bestMs = 0;
        s_costVec = s_costPad = s_costTri4 = s_costTri1 = 0;
        CostRing cr = {0, ringBytes + 64u};
        const RingAlloc ra = {costAlloc, costIndex, &cr};
        const double t0 = ico_thread_now_ms();
        for (uint32_t r = 0; r < repeats && ok; r++) {
            /* the render thread's part before the workers: the commands
               added, their draws reserved, the list block */
            if (r == 0u) {
                fprintf(stderr, "rd_plain_cost: adding the commands\n");
            }
            const double a0 = ico_thread_now_ms();
            cr.used = 0;
            uint32_t listCap = 0;
            for (uint32_t i = 0; i < n; i++) {
                if (!fillCmd(&cmds[i], &ins[i].c, &ra, &listCap)) {
                    ok = false;
                }
            }
            const uint64_t listOff = costAlloc(&cr, (uint64_t)listCap * 4u);
            if (listOff == ~0ull) {
                snprintf(why, cap, "%s: the test's ring too small", path);
                ok = false;
                break;
            }
            const double a1 = ico_thread_now_ms();
            addMs += a1 - a0;
            if (r == 0u) {
                fprintf(stderr, "rd_plain_cost: phase A (vertices, flags, verdicts)\n");
            }
            s_stageMs = stage;
            for (uint32_t i = 0; i < n; i++) {
                prepCmd(&cmds[i], &sc);
            }
            if (r == 0u) {
                fprintf(stderr, "rd_plain_cost: placing the lists, phase B (records, lists)\n");
            }
            const double p0 = ico_thread_now_ms();
            assignLists(cmds, n, listOff, listCap);
            const double p1 = ico_thread_now_ms();
            assignMs += p1 - p0;
            for (uint32_t i = 0; i < n; i++) {
                writeCmd(&cmds[i], &sc, ring);
            }
            s_stageMs = NULL;
            if (r == 0u) {
                fprintf(stderr, "rd_plain_cost: finding the draws\n");
            }
            /* the render thread's look-ups: every draw found by its command
               and its range and flags, in the draws' order */
            const double f0 = ico_thread_now_ms();
            uint32_t at = 0, found = 0;
            for (uint32_t i = 0; i < n; i++) {
                const PlainCmd *k = findIn(cmds, n, &ins[i], &at);
                for (uint32_t j = 0; k != NULL && j < ins[i].c.nVar; j++) {
                    const RdPlainVarSpec *sp = &ins[i].vars[j];
                    for (uint32_t m = 0; m < k->nVar; m++) {
                        const PlainVar *v = &k->var[m];
                        if (v->ok && v->first == sp->first && v->count == sp->count &&
                            v->drawZ == sp->drawZ) {
                            found++;
                            break;
                        }
                    }
                }
            }
            const double f1 = ico_thread_now_ms();
            findMs += f1 - f0;
            out->found = found;
            /* the quickest repeat: what the work costs with nothing else
               on the machine in its way (the mean carries the first
               repeat's page faults and whatever ran beside the test) */
            if (r == 0u || f1 - a0 < bestMs) {
                bestMs = f1 - a0;
            }
        }
        const double t1 = ico_thread_now_ms();
        scratchFree(&sc);
        const double rp = (double)(repeats ? repeats : 1u);
        out->totalMs = (t1 - t0) / rp;
        out->bestMs = bestMs;
        for (int i = 0; i < 4; i++) {
            out->ms[i] = stage[i] / rp;
        }
        const uint32_t rn = repeats ? repeats : 1u;
        out->vecVertices = s_costVec / rn;
        out->padLanes = s_costPad / rn;
        out->tri4 = s_costTri4 / rn;
        out->tri1 = s_costTri1 / rn;
        out->lanes = rd_plain_lane_name();
        out->addMs = addMs / rp;
        out->assignMs = assignMs / rp;
        out->findMs = findMs / rp;
        for (uint32_t i = 0; i < n; i++) {
            for (uint32_t j = 0; j < cmds[i].nVar; j++) {
                const PlainVar *v = &cmds[i].var[j];
                out->kept += v->ok ? v->n / 3u : 0u;
                out->values += v->ok ? v->n : 0u;
                out->bytes += v->ok ? v->bytes : 0u;
                out->draws += 1u;
                out->failed += v->ok ? 0u : 1u;
            }
        }
    }
    free(ring);
    for (uint32_t i = 0; cmds != NULL && i < n; i++) {
        free(cmds[i].soaMem);
        free(cmds[i].tf);
        free(cmds[i].tl);
        free(cmds[i].ver);
        free(cmds[i].rank);
    }
    free(cmds);
    for (uint32_t i = 0; i < n; i++) {
        free(ins[i].stream);
        free(ins[i].marks);
        free(ins[i].values);
    }
    free(ins);
    return ok;
}

/* OpenGL ES takes a flat output from the triangle's last corner
   (RhiLimits.provokingLast): the planes go with its value 2, in the
   triangle's own slot (form k 3: plain_corner.hlsl), the same planes */
static uint32_t planesCorner(void)
{
    const RhiLimits *l = g_rd.hasDevice ? rhi_limits() : NULL;
    return l != NULL && l->provokingLast ? 2u : 0u;
}
