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
#include "rd_plain_rule.h" /* rd_plain_verdict */
#include "rd_plain_tri.h"

/* rd_replay_vu.c: a ring range's first qword in t5 */
bool rd__vu_ring_index(uint64_t off, uint64_t size, uint32_t *out);

/* One command of a replay: its inputs copied, its vertices' and triangles'
   words (rd_plain_eval.h, rd_plain_tri.h) once evaluated */
typedef struct PlainCmd {
    const void *key;
    IcoVuCB cb;
    IcoFrameCB fr;
    uint32_t bones[240][4];
    bool hasBones;
    uint32_t (*stream)[4];
    uint64_t streamCap;
    uint32_t streamQw;
    uint32_t zeroWord, first, count;
    char mesh[24];
    RdPlainVtx *vtx;
    RdPlainTri *tri;
    uint32_t vtxCap, triCap;
    double ms; /* its evaluation's time */
    bool ok;
} PlainCmd;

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
    bool running;   /* handed to the workers, not yet joined */
    double startMs; /* when */
    PlainCmd *cur;  /* the command the draws are of */
    /* the current command's view (borrowed from cur) */
    const void *key;
    uint32_t replay;
    bool ok;
    IcoVuCB cb;
    IcoFrameCB fr;
    uint32_t (*stream)[4];
    uint32_t streamQw;
    uint32_t first, count;
    char mesh[24];
    RdPlainVtx *vtx;
    RdPlainTri *tri;
    /* for the draw being built (stamped): a shared corner's index value by
       its vertex, position code and side band (8 a vertex), a triangle's
       verdict by its kick */
    uint32_t *at, *stamp, stampNow, atCap;
    uint32_t *ver, *verStamp, verCap;
    uint32_t *dStamp; /* a vertex's dense record written this draw */
    /* counts over the process */
    uint64_t draws, replays, trisIn, trisOut, values, corners, shared, slots, bytes, bytesUnshared,
        fallbacks, counted, countedValues;
    /* the evaluation: vertices, the workers' wall and CPU ms, the render
       thread's own ms in the plain path (of it waiting for the workers),
       the replays it ran in */
    uint64_t evalVertices, evalReplays;
    double wallMs, cpuMs, renderMs, waitMs;
    /* the records by form and cause (dense, a GS record of its own, raw: the
       position the GPU clips, a culled corner, the later bias) */
    uint64_t recDense, recGs, recClip, recCulled, recLater;
    uint32_t lastReplay;
    uint32_t taken; /* draws asked to take (ICO_RD_PLAIN_DRAW_MAX) */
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

/* a command's words, in round to nearest (the shader's), the caller's mode
   put back */
static void evaluate(PlainCmd *c)
{
    const double t0 = ico_thread_now_ms();
    const int mode = fegetround();
    if (mode != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    const uint32_t clip = c->cb.draw[2] & ICO_VU_CLIP_MASK;
    const uint32_t (*stream)[4] = (const uint32_t (*)[4])c->stream;
    for (uint32_t id = 0; id < c->count; id++) {
        rd_plain_prelit_vertex(&c->cb, stream, c->streamQw, c->cb.rec[2] + id, clip, &c->vtx[id]);
    }
    const RdPlainTriIn in = {
        &c->cb, &c->fr,      c->hasBones ? (const uint32_t (*)[4])c->bones : NULL,
        stream, c->streamQw, c->zeroWord};
    for (uint32_t j = 0; j + 2u < c->count; j++) {
        rd_plain_tri(&in, c->cb.rec[2] + 2u + j, &c->vtx[j], &c->vtx[j + 1u], &c->vtx[j + 2u],
                     &c->tri[j]);
    }
    if (mode != FE_TONEAREST) {
        fesetround(mode);
    }
    c->ms = ico_thread_now_ms() - t0;
    c->ok = true;
}

static void workerMain(void *arg)
{
    (void)arg;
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
            evaluate(&s_pd.cmds[i]);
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
        s_pool.thread[i] = ico_thread_create(workerMain, NULL);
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

/* the workers' run joined (the render thread waits the rest) */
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
    s_pd.ok = false;
}

bool rd__plain_cmd_add(const RdPlainCmd *c)
{
    const double t0 = ico_thread_now_ms();
    if (s_pd.running || c->count < 3u || c->cb == NULL || c->fr == NULL ||
        s_pd.cmdReplay != g_rd.replayCounter) {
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
    if (c->streamQw > k->streamCap) {
        void *g = realloc(k->stream, (size_t)c->streamQw * 16u);
        if (g == NULL) {
            return false;
        }
        k->stream = g;
        k->streamCap = c->streamQw;
    }
    if (!grow((void **)&k->vtx, &k->vtxCap, c->count, sizeof(*k->vtx)) ||
        !grow((void **)&k->tri, &k->triCap, c->count, sizeof(*k->tri))) {
        return false;
    }
    memcpy(k->stream, c->stream, (size_t)c->streamQw * 16u);
    k->streamQw = c->streamQw;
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
    snprintf(k->mesh, sizeof(k->mesh), "%s", c->mesh != NULL ? c->mesh : "?");
    k->ok = false;
    k->ms = 0.0;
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
            evaluate(&s_pd.cmds[i]);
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

/* the per-draw tables for a command of count vertices */
static bool drawTables(uint32_t count)
{
    const uint32_t atOld = s_pd.atCap, verOld = s_pd.verCap;
    if (!grow((void **)&s_pd.at, &s_pd.atCap, 8u * count, sizeof(*s_pd.at)) ||
        !grow((void **)&s_pd.ver, &s_pd.verCap, count, sizeof(*s_pd.ver))) {
        return false;
    }
    if (s_pd.atCap != atOld || s_pd.stamp == NULL) {
        void *st = realloc(s_pd.stamp, (size_t)s_pd.atCap * sizeof(*s_pd.stamp));
        if (st == NULL) {
            return false;
        }
        s_pd.stamp = st;
        memset(s_pd.stamp, 0, (size_t)s_pd.atCap * sizeof(*s_pd.stamp));
        s_pd.stampNow = 0;
    }
    if (s_pd.verCap != verOld || s_pd.verStamp == NULL || s_pd.dStamp == NULL) {
        void *st = realloc(s_pd.verStamp, (size_t)s_pd.verCap * sizeof(*s_pd.verStamp));
        if (st == NULL) {
            return false;
        }
        s_pd.verStamp = st;
        void *ds = realloc(s_pd.dStamp, (size_t)s_pd.verCap * sizeof(*s_pd.dStamp));
        if (ds == NULL) {
            return false;
        }
        s_pd.dStamp = ds;
        memset(s_pd.verStamp, 0, (size_t)s_pd.verCap * sizeof(*s_pd.verStamp));
        memset(s_pd.dStamp, 0, (size_t)s_pd.verCap * sizeof(*s_pd.dStamp));
        s_pd.stampNow = 0;
    }
    if (s_pd.stampNow == 0u) {
        memset(s_pd.stamp, 0, (size_t)s_pd.atCap * sizeof(*s_pd.stamp));
        memset(s_pd.verStamp, 0, (size_t)s_pd.verCap * sizeof(*s_pd.verStamp));
        memset(s_pd.dStamp, 0, (size_t)s_pd.verCap * sizeof(*s_pd.dStamp));
    }
    return true;
}

/* the command k the draws are of */
static bool selectCmd(PlainCmd *k)
{
    if (!k->ok || !drawTables(k->count)) {
        return false;
    }
    s_pd.cur = k;
    s_pd.key = k->key;
    s_pd.replay = g_rd.replayCounter;
    s_pd.cb = k->cb;
    s_pd.fr = k->fr;
    s_pd.stream = k->stream;
    s_pd.streamQw = k->streamQw;
    s_pd.first = k->first;
    s_pd.count = k->count;
    snprintf(s_pd.mesh, sizeof(s_pd.mesh), "%s", k->mesh);
    s_pd.vtx = k->vtx;
    s_pd.tri = k->tri;
    s_pd.ok = true;
    return true;
}

bool rd__plain_cmd_ready(const void *key)
{
    if (s_pd.ok && s_pd.key == key && s_pd.replay == g_rd.replayCounter) {
        return true;
    }
    if (s_pd.cmdReplay != g_rd.replayCounter) {
        return false;
    }
    joinAll(); /* the draws need the words now */
    for (uint32_t i = 0; i < s_pd.nCmd; i++) {
        if (s_pd.cmds[i].key == key) {
            return selectCmd(&s_pd.cmds[i]);
        }
    }
    return false;
}

bool rd__plain_cmd_set(const RdPlainCmd *c)
{
    /* a command the replay's start did not add: evaluated here, alone */
    if (s_pd.cmdReplay != g_rd.replayCounter) {
        rd__plain_replay_begin();
    }
    joinAll();
    if (!rd__plain_cmd_add(c)) {
        return false;
    }
    const double t0 = ico_thread_now_ms();
    PlainCmd *k = &s_pd.cmds[s_pd.nCmd - 1u];
    evaluate(k);
    s_pd.renderMs += ico_thread_now_ms() - t0;
    s_pd.cpuMs += k->ms;
    s_pd.evalVertices += k->count;
    return selectCmd(k);
}

bool rd__plain_draw_take(uint32_t pass, int list)
{
    const uint32_t n = s_pd.taken++;
    if (s_pd.maxSet && n >= s_pd.max) {
        return false;
    }
    if (s_pd.maxSet && n + 1u == s_pd.max) {
        rd__log("plain draw: draw %u (the last ICO_RD_PLAIN_DRAW_MAX takes): replay %u, pass %u, "
                "list %d, mesh %s, vertices %u + %u",
                n, g_rd.replayCounter, pass, list, s_pd.mesh, s_pd.first, s_pd.count);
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
    /* the room a draw takes before it knows its corners: every value its
       own corner at its largest, and the list; a code 36 command's cut and
       kick draws take the range twice */
    const uint64_t one = (uint64_t)indexCount * (RD_PLAIN_CORNER_MAX_QW * 16u + 4u) + 64u;
    return 2u * one;
}

static uint32_t maxIndexValue(void)
{
    const uint32_t m = rhi_limits()->maxDrawIndexedIndexValue;
    return m == 0u ? 0xFFFFFFu : (m < 0xFFFFFFFEu ? m : 0xFFFFFFFEu);
}

/* the verdict of the command's triangle j under the draw's flags (stamped
   per draw): at | exact << 2 | beside << 3 | culled << 4 */
static uint32_t verdictOf(uint32_t j, uint32_t drawZ)
{
    if (s_pd.verStamp[j] == s_pd.stampNow) {
        return s_pd.ver[j];
    }
    uint32_t exact = 0, beside = 0, culled = 0;
    const uint32_t at = rd_plain_verdict(&s_pd.cb, s_pd.tri[j].a[0], s_pd.tri[j].c, drawZ, &exact,
                                         &beside, &culled);
    const uint32_t v = at | (exact << 2) | (beside << 3) | (culled << 4);
    s_pd.ver[j] = v;
    s_pd.verStamp[j] = s_pd.stampNow;
    return v;
}

static uint32_t fBits(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof(u));
    return u;
}

static uint32_t packBytes(const float c[4], bool *ok)
{
    uint32_t w = 0;
    for (int i = 0; i < 4; i++) {
        const float v = c[i];
        if (!(v >= 0.0f && v <= 255.0f) || v != (float)(uint32_t)v) {
            *ok = false;
            return 0;
        }
        w |= (uint32_t)v << (8 * i);
    }
    return w;
}

/* The draw being built: the ring block (the dense GS records of its
   vertices lo .. hi at stride qwords each, then the other records, then the
   triangles' qwords), its first qword in t5 */
typedef struct Build {
    uint8_t *ring;
    uint64_t off; /* the block's ring offset */
    uint32_t q0;  /* its first qword in t5 */
    uint32_t lo, stride;
    uint32_t denseQw, sparseAt, sparseEnd, slotAt, slotEnd;
    const RdPlainTriIn *in;
    uint32_t dense, sparse, slots; /* records written */
    bool ok;
} Build;

static uint32_t *ringWords(const Build *b, uint32_t qw)
{
    return (uint32_t *)(b->ring + b->off + (uint64_t)qw * 16u);
}

/* the dense GS record of vertex vid (written once a draw): its qword in t5 */
static uint32_t denseOf(Build *b, uint32_t vid)
{
    const uint32_t at = (vid - b->lo) * b->stride;
    if (s_pd.dStamp[vid] != s_pd.stampNow) {
        const RdPlainVtx *v = &s_pd.vtx[vid];
        uint32_t *w = ringWords(b, at);
        memset(w, 0, (size_t)b->stride * 16u);
        w[0] = (uint32_t)v->gx;
        w[1] = (uint32_t)v->gy;
        w[2] = (uint32_t)v->gz;
        w[3] = b->stride == 3u ? 4u : 0u;
        memcpy(&w[4], v->stq, 12);
        w[7] = v->rgba[0] | (v->rgba[1] << 8) | (v->rgba[2] << 16) | (v->rgba[3] << 24);
        if (b->stride == 3u) {
            w[8] = fBits(rd_plain_plane_distance(b->in, s_pd.first + vid));
        }
        s_pd.dStamp[vid] = s_pd.stampNow;
        b->dense++;
    }
    return b->q0 + at;
}

static bool sameBits(const float *a, const float *b, size_t n)
{
    return memcmp(a, b, n * sizeof(float)) == 0;
}

/* corner o of vertex vid as a record: the dense one where o is it, else a
   GS record of its own, else a raw one; its index value (form in the low
   two bits) */
static uint32_t placeCorner(Build *b, const RdPlainOut *o, uint32_t vid, bool later)
{
    const RdPlainVtx *v = &s_pd.vtx[vid];
    float gs[4], gw[4], col[4];
    rd_plain_gs_position(b->in->fr, v->gx, v->gy, v->gz, false, gs);
    rd_plain_gs_position(b->in->fr, v->gx, v->gy, v->gz, true, gw);
    for (int i = 0; i < 4; i++) {
        col[i] = (float)v->rgba[i];
    }
    const bool vert = sameBits(o->col, col, 4) && sameBits(o->stq, v->stq, 3);
    const float denseX = b->stride == 3u ? rd_plain_plane_distance(b->in, s_pd.first + vid) : 1.0f;
    if (!later && vert && sameBits(o->pos, gs, 4) && fBits(o->plane[0]) == fBits(denseX) &&
        fBits(o->plane[1]) == 0u) {
        s_pd.recDense++;
        return denseOf(b, vid) * 4u;
    }
    const bool wrap = !sameBits(o->pos, gs, 4) && sameBits(o->pos, gw, 4);
    const uint32_t py = fBits(o->plane[1]);
    const bool gsForm =
        !later && vert && (sameBits(o->pos, gs, 4) || wrap) && (py == 0u || py == fBits(1.0f));
    const uint32_t need = gsForm && fBits(o->plane[0]) == fBits(1.0f) ? 2u : 3u;
    if (b->sparseAt + need > b->sparseEnd) {
        b->ok = false;
        return 0;
    }
    uint32_t *w = ringWords(b, b->sparseAt);
    memset(w, 0, (size_t)need * 16u);
    const uint32_t q = b->q0 + b->sparseAt;
    b->sparseAt += need;
    b->sparse++;
    bool fits = true;
    const uint32_t cw = packBytes(o->col, &fits);
    memcpy(&w[4], o->stq, 12);
    w[7] = cw;
    if (gsForm) {
        s_pd.recGs++;
        w[0] = (uint32_t)v->gx;
        w[1] = (uint32_t)v->gy;
        w[2] = (uint32_t)v->gz;
        w[3] = (wrap ? 1u : 0u) | (py != 0u ? 2u : 0u) | (need == 3u ? 4u : 0u);
        if (need == 3u) {
            w[8] = fBits(o->plane[0]);
        }
        return q * 4u;
    }
    if (!fits) {
        b->ok = false;
        return 0;
    }
    memcpy(&w[0], o->pos, 16);
    memcpy(&w[8], o->plane, 8);
    if (later) {
        s_pd.recLater++;
    } else if (o->pos[0] == 2.0f && o->pos[1] == 2.0f && o->pos[2] == 2.0f && o->pos[3] == 1.0f) {
        s_pd.recCulled++;
    } else {
        s_pd.recClip++;
    }
    return q * 4u + 1u;
}

static bool build(const uint32_t *values, uint32_t count, uint32_t drawZ, bool merge,
                  uint64_t *ibOff, uint32_t *outCount);

bool rd__plain_draw_build(const uint32_t *values, uint32_t count, uint32_t drawZ, bool merge,
                          uint64_t *ibOff, uint32_t *outCount)
{
    const double t0 = ico_thread_now_ms();
    const bool ok = build(values, count, drawZ, merge, ibOff, outCount);
    s_pd.renderMs += ico_thread_now_ms() - t0;
    return ok;
}

static bool build(const uint32_t *values, uint32_t count, uint32_t drawZ, bool merge,
                  uint64_t *ibOff, uint32_t *outCount)
{
    if (!s_pd.ok || values == NULL || count < 3u || count % 3u != 0u) {
        rd__plain_draw_fallback("no command evaluated, or no list of whole triangles");
        return false;
    }
    if (s_pd.fr.z[3] != 0.0f) {
        rd__plain_draw_fallback("positions off the GS grid (ICO_RD_VU_OFFGRID)");
        return false;
    }
    const uint32_t kicks = s_pd.count - 2u;
    /* every value within the command */
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t kick = values[i] >> 2, corner = values[i] & 3u;
        if (corner > 2u || kick < s_pd.first + 2u || kick - s_pd.first - 2u >= kicks) {
            rd__plain_draw_fallback("an index value outside its command");
            return false;
        }
    }
    if (++s_pd.stampNow == 0u) {
        memset(s_pd.stamp, 0, (size_t)s_pd.atCap * sizeof(*s_pd.stamp));
        memset(s_pd.verStamp, 0, (size_t)s_pd.verCap * sizeof(*s_pd.verStamp));
        memset(s_pd.dStamp, 0, (size_t)s_pd.verCap * sizeof(*s_pd.dStamp));
        s_pd.stampNow = 1u;
    }
    const uint32_t rule = s_pd.cb.rec[3];
    const bool chain = (rule & ICO_VU_TRI_CHAIN) != 0u;
    const uint32_t stride = chain && s_pd.cb.batch[2] != 0u ? 3u : 2u;
    /* the verdicts first: the kept triangles, the vertices their corners and
       planes take, the unshared form's bytes */
    uint32_t kept = 0, lo = UINT32_MAX, hi = 0;
    uint64_t unshared = 0;
    for (uint32_t t = 0; t < count; t += 3u) {
        bool culled = true;
        uint32_t tlo = UINT32_MAX, thi = 0;
        for (uint32_t c = 0; c < 3u; c++) {
            const uint32_t j = (values[t + c] >> 2) - s_pd.first - 2u;
            const uint32_t v = verdictOf(j, drawZ);
            culled = culled && (v & 16u) != 0u;
            const uint32_t vid = j + (values[t + c] & 3u);
            tlo = vid < tlo ? vid : tlo;
            thi = j + 2u > thi ? j + 2u : thi;
            /* the unshared form: a corner a value, the flat lanes with it at
               a provoking corner whose planes hold */
            const bool planes = (values[t + c] & 3u) == 0u && (v & 4u) != 0u &&
                                s_pd.fr.vp[0] != 0.0f && (v & 16u) == 0u;
            unshared += 4u * 16u + (planes ? 7u * 16u : 0u) + 4u;
        }
        if (!culled || t == 0u) {
            /* (the first triangle's too: a draw of culled ones keeps it) */
            lo = tlo < lo ? tlo : lo;
            hi = thi > hi ? thi : hi;
        }
        kept += culled ? 0u : 1u;
    }
    if (hi - lo + 1u > count + 2u) {
        rd__plain_draw_fallback("its vertices spread wider than its list");
        return false;
    }
    const uint32_t listN = kept != 0u ? 3u * kept : 3u;
    const uint32_t denseQw = (hi - lo + 1u) * stride;
    const uint32_t sparseQw = listN * 3u, slotQw = listN / 3u;
    const uint64_t blockBytes = ((uint64_t)denseQw + sparseQw + slotQw) * 16u;
    const uint64_t bOff = rd__ring_alloc(blockBytes, 16);
    const uint64_t lOff = bOff == ~0ull ? ~0ull : rd__ring_alloc((uint64_t)listN * 4u, 16);
    uint32_t q0 = 0;
    if (lOff == ~0ull || !rd__vu_ring_index(bOff, blockBytes, &q0) ||
        ((uint64_t)q0 + blockBytes / 16u) * 4u + 3u > maxIndexValue()) {
        rd__plain_draw_fallback("the ring full, or its corners past t5 or the index range");
        return false;
    }
    Build b;
    memset(&b, 0, sizeof(b));
    b.ring = g_rd.ringMap[rd__ring_slot()];
    b.off = bOff;
    b.q0 = q0;
    b.lo = lo;
    b.stride = stride;
    b.denseQw = denseQw;
    b.sparseAt = denseQw;
    b.sparseEnd = denseQw + sparseQw;
    b.slotAt = b.sparseEnd;
    b.slotEnd = b.sparseEnd + slotQw;
    b.ok = true;
    const RdPlainTriIn in = {&s_pd.cb,      &s_pd.fr, NULL, (const uint32_t (*)[4])s_pd.stream,
                             s_pd.streamQw, 0};
    b.in = &in;
    uint32_t *list = (uint32_t *)(b.ring + lOff);
    const int mode = fegetround();
    if (mode != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    uint32_t n = 0, shared = 0;
    for (uint32_t t = 0; t < count && b.ok; t += 3u) {
        bool culled = true;
        for (uint32_t c = 0; c < 3u; c++) {
            const uint32_t j = (values[t + c] >> 2) - s_pd.first - 2u;
            culled = culled && (verdictOf(j, drawZ) & 16u) != 0u;
        }
        /* a triangle every corner of which is VU_CULLED draws nothing (the
           first kept where none is, so the draw stays a draw) */
        if (culled && !(kept == 0u && t == 0u)) {
            continue;
        }
        for (uint32_t c = 0; c < 3u && b.ok; c++) {
            const uint32_t v = values[t + c];
            const uint32_t kick = v >> 2, corner = v & 3u;
            const uint32_t j = kick - s_pd.first - 2u;
            const uint32_t ver = verdictOf(j, drawZ);
            const uint32_t vid = j + corner;
            const bool cul = (ver & 16u) != 0u;
            /* the later bias is its triangle's: such a corner is its own */
            const bool later = chain && (s_pd.tri[j].a[0] & RD_PLAIN_TF_LATER) != 0u && !cul;
            const uint32_t slot = vid * 8u + (ver & 3u) * 2u + ((ver >> 3) & 1u);
            uint32_t value;
            if (!later && s_pd.stamp[slot] == s_pd.stampNow) {
                value = s_pd.at[slot];
                shared++;
            } else {
                RdPlainOut o;
                rd_plain_corner(&in, kick, corner, &s_pd.vtx[j], &s_pd.tri[j], drawZ, merge, &o);
                value = placeCorner(&b, &o, vid, later);
                if (!later) {
                    s_pd.stamp[slot] = s_pd.stampNow;
                    s_pd.at[slot] = value;
                }
            }
            /* the provoking corner of a triangle whose planes hold (as
               rd_plain_corner decides them): its planes made in the vertex
               shader from its three vertices' GS records */
            const bool planes =
                c == 0u && corner == 0u && !cul && (ver & 4u) != 0u && s_pd.fr.vp[0] != 0.0f;
            if (planes && b.ok) {
                const uint32_t qa = denseOf(&b, j);
                (void)denseOf(&b, j + 1u);
                (void)denseOf(&b, j + 2u);
                const uint32_t k = (s_pd.tri[j].a[0] >> RD_PLAIN_TF_ANCHOR_SHIFT) & 3u;
                uint32_t *fw = ringWords(&b, qa - b.q0);
                fw[3] = (fw[3] & ~(3u << 3)) | (k << 3);
                if (value == qa * 4u) {
                    value |= 2u;
                } else if (b.slotAt < b.slotEnd) {
                    uint32_t *sw = ringWords(&b, b.slotAt);
                    sw[0] = value;
                    sw[1] = qa;
                    sw[2] = sw[3] = 0u;
                    value = (b.q0 + b.slotAt) * 4u + 3u;
                    b.slotAt++;
                    b.slots++;
                } else {
                    b.ok = false;
                }
            }
            list[n++] = value;
        }
    }
    if (mode != FE_TONEAREST) {
        fesetround(mode);
    }
    if (!b.ok) {
        rd__plain_draw_fallback("a corner's lanes outside the packed forms, or its room");
        return false;
    }
    *ibOff = lOff;
    *outCount = n;
    s_pd.draws++;
    if (s_pd.lastReplay != g_rd.replayCounter) {
        s_pd.lastReplay = g_rd.replayCounter;
        s_pd.replays++;
    }
    const uint64_t bytes =
        ((uint64_t)b.dense * stride + (b.sparseAt - b.denseQw) + (b.slotAt - b.sparseEnd)) * 16u +
        (uint64_t)n * 4u;
    s_pd.trisIn += count / 3u;
    s_pd.trisOut += n / 3u;
    s_pd.values += n;
    s_pd.corners += b.dense + b.sparse;
    s_pd.shared += shared;
    s_pd.slots += b.slots;
    s_pd.bytes += bytes;
    s_pd.bytesUnshared += unshared;
    g_rdPerf.uploadStreamBytes += bytes;
    return true;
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
        free(s_pd.cmds[i].stream);
        free(s_pd.cmds[i].vtx);
        free(s_pd.cmds[i].tri);
    }
    free(s_pd.cmds);
    s_pd.cmds = NULL;
    s_pd.nCmd = s_pd.capCmd = 0;
    s_pd.cur = NULL;
    free(s_pd.at);
    free(s_pd.stamp);
    free(s_pd.ver);
    free(s_pd.verStamp);
    free(s_pd.dStamp);
    s_pd.ver = s_pd.verStamp = s_pd.dStamp = NULL;
    s_pd.verCap = 0;
    s_pd.stream = NULL;
    s_pd.vtx = NULL;
    s_pd.tri = NULL;
    s_pd.at = NULL;
    s_pd.stamp = NULL;
    s_pd.atCap = 0;
    s_pd.ok = false;
    s_pd.key = NULL;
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
        "culled, %llu later",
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
        s_pd.replays ? s_pd.waitMs / (double)s_pd.replays : 0.0, (unsigned long long)s_pd.recDense,
        (unsigned long long)s_pd.recGs, (unsigned long long)s_pd.recClip,
        (unsigned long long)s_pd.recCulled, (unsigned long long)s_pd.recLater);
}
