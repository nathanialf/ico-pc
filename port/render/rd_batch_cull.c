/* rd_batch_cull.c: the batches that draw nothing (rd_batch_cull.h). */
#include "rd_batch_cull.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_native.h"
#include "rd_velocity.h" /* RD_VU_PREV */

static int s_sabotage;

/* ------------------------------------------------------------ the test */

/* sign * h[lane] + c * h.w of the four columns m, h = m[0] x + m[1] y +
   m[2] z + m[3] w */
static RdBcPlane plane(const float (*m)[4], int lane, double sign, double c)
{
    RdBcPlane p;
    for (int k = 0; k < 4; k++) {
        const double a = (double)m[k][lane], w = (double)m[k][3];
        p.n[k] = sign * a + c * w;
        p.t[k] = RD_VIS_TOL * (fabs(sign * a) + fabs(c * w));
    }
    return p;
}

/* a box's lanes as the programs read them (rd_vis.c rd__vis_test: w 1, or
   under code 36 the stream's over its range, and 1) */
typedef struct Lanes {
    double lo[4], hi[4], a[4];
} Lanes;

static Lanes lanesOf(const RdVisBox *b, bool wRange)
{
    Lanes l;
    for (int k = 0; k < 3; k++) {
        l.lo[k] = (double)b->lo[k];
        l.hi[k] = (double)b->hi[k];
    }
    l.lo[3] = wRange && b->lo[3] < 1.0f ? (double)b->lo[3] : 1.0;
    l.hi[3] = wRange && b->hi[3] > 1.0f ? (double)b->hi[3] : 1.0;
    if (s_sabotage == 1) {
        for (int k = 0; k < 3; k++) {
            const double c = (l.lo[k] + l.hi[k]) * 0.5, e = (l.hi[k] - l.lo[k]) * 0.25;
            l.lo[k] = c - e;
            l.hi[k] = c + e;
        }
    }
    for (int k = 0; k < 4; k++) {
        const double x = fabs(l.lo[k]), y = fabs(l.hi[k]);
        l.a[k] = x > y ? x : y;
    }
    return l;
}

/* the plane's largest and least value over the box: a linear form's, lane
   by lane */
static double most(const RdBcPlane *p, const Lanes *l)
{
    double s = 0.0;
    for (int k = 0; k < 4; k++) {
        s += p->n[k] * (p->n[k] > 0.0 ? l->hi[k] : l->lo[k]);
    }
    return s;
}

static double least(const RdBcPlane *p, const Lanes *l)
{
    double s = 0.0;
    for (int k = 0; k < 4; k++) {
        s += p->n[k] * (p->n[k] > 0.0 ? l->lo[k] : l->hi[k]);
    }
    return s;
}

static double tolOf(const RdBcPlane *p, const Lanes *l)
{
    return p->t[0] * l->a[0] + p->t[1] * l->a[1] + p->t[2] * l->a[2] + p->t[3] * l->a[3];
}

static bool beyond(const RdBcPlane *p, const Lanes *l)
{
    return most(p, l) < -tolOf(p, l);
}

/* whether every vertex of the box whose h.w (as the shader has it) is not
   above 0 has the clip flag (axis, sign): each of its two forms g plus
   k h.w, k >= 0, above the tolerances of all three.  k takes g's slope
   along h.w's gradient out */
static bool eyeFlag(const float (*mem)[4], int axis, double sign, const Lanes *l)
{
    const float (*m)[4] = &mem[16];
    const float (*c)[4] = &mem[20];
    double d2 = 0.0;
    for (int k = 0; k < 3; k++) {
        d2 += (double)m[k][3] * (double)m[k][3];
    }
    if (!(d2 > 0.0)) {
        return false;
    }
    for (int q = 0; q < 2; q++) {
        RdBcPlane g = plane(c, axis, sign, q ? 1.0 : -1.0);
        double along = 0.0;
        for (int k = 0; k < 3; k++) {
            along += g.n[k] * (double)m[k][3];
        }
        const double f = along < 0.0 ? -along / d2 : 0.0;
        for (int k = 0; k < 4; k++) {
            g.n[k] += f * (double)m[k][3];
            /* twice: the forms' own roundings and h.w's, times f */
            g.t[k] = 2.0 * (g.t[k] + RD_VIS_TOL * f * fabs((double)m[k][3]));
        }
        if (!(least(&g, l) > tolOf(&g, l))) {
            return false;
        }
    }
    return true;
}

static bool finite16(const float (*m)[4])
{
    for (int i = 0; i < 4; i++) {
        for (int k = 0; k < 4; k++) {
            if (!isfinite(m[i][k])) {
                return false;
            }
        }
    }
    return true;
}

bool rd__bc_rule(RdBcRule *out, const float (*mem)[4], uint8_t clip, bool flags, bool rejects,
                 const RdVisRect *r, const RdVisBox *whole)
{
    memset(out, 0, sizeof(*out));
    const bool scissor = clip == RD_VU_CLIP_SCISSOR;
    if ((!scissor && clip != RD_VU_CLIP_REGION) || whole->n == 0 || !finite16(&mem[16]) ||
        (scissor && flags && !finite16(&mem[20]))) {
        return false;
    }
    for (int k = 0; k < 4; k++) {
        if (!isfinite(whole->lo[k]) || !isfinite(whole->hi[k])) {
            return false;
        }
    }
    const float (*m)[4] = &mem[16];
    out->wRange = scissor;
    out->eye = plane(m, 3, 0.0, -1.0);
    const Lanes l = lanesOf(whole, scissor);
    RdBcPair all[11];
    uint32_t n = 0;
    if (scissor && flags && rejects) {
        for (int a = 0; a < 3; a++) {
            for (int s = 0; s < 2; s++) {
                const double sg = s ? 1.0 : -1.0; /* past +w where s is 0 */
                all[n].p[0] = plane(&mem[20], a, sg, 1.0);
                all[n].p[1] = plane(&mem[20], a, sg, -1.0);
                all[n].front = false;
                all[n++].verdict = RD_BC_CLIP;
            }
        }
    }
    if (!scissor) {
        all[n].p[0] = all[n].p[1] = plane(m, 3, 0.0, 1.0);
        all[n].front = false;
        all[n++].verdict = RD_BC_BEHIND;
    }
    bool front = scissor && !beyond(&out->eye, &l);
    for (int a = 2; front && flags && a >= 0; a--) {
        front = !eyeFlag(mem, a, -1.0, &l) && !eyeFlag(mem, a, 1.0, &l);
    }
    /* the sides (rd_vis.c planesOf) */
    for (int e = 0; e < 2; e++) {
        const double g = e ? RD_VIS_MARGIN_IN : RD_VIS_MARGIN;
        all[n].p[e] = plane(m, 0, 1.0, -(r->x0 - g));
        all[n + 1].p[e] = plane(m, 0, -1.0, r->x1 + g);
        all[n + 2].p[e] = plane(m, 1, 1.0, -(r->y0 - g));
        all[n + 3].p[e] = plane(m, 1, -1.0, r->y1 + g);
    }
    for (int s = 0; s < 4; s++) {
        all[n].front = front;
        all[n++].verdict = RD_BC_BESIDE;
    }
    /* those a part of the box can be beyond */
    for (uint32_t i = 0; i < n; i++) {
        if (least(&all[i].p[0], &l) < 0.0 && least(&all[i].p[1], &l) < 0.0) {
            out->pair[out->n++] = all[i];
        }
    }
    return out->n != 0;
}

int rd__bc_box(const RdBcRule *r, const RdVisBox *b)
{
    if (b->n == 0) {
        return RD_BC_KEEP;
    }
    const Lanes l = lanesOf(b, r->wRange);
    int front = -1;
    for (uint32_t i = 0; i < r->n; i++) {
        const RdBcPair *p = &r->pair[i];
        if (p->front) {
            front = front < 0 ? beyond(&r->eye, &l) : front;
            if (!front) {
                continue;
            }
        }
        if (beyond(&p->p[0], &l) && beyond(&p->p[1], &l)) {
            return p->verdict;
        }
    }
    if (s_sabotage == 2 &&
        least(&(RdBcPlane){{-r->eye.n[0], -r->eye.n[1], -r->eye.n[2], -r->eye.n[3]}, {0}}, &l) <
            0.0) {
        return RD_BC_BEHIND;
    }
    return RD_BC_KEEP;
}

void rd__bc_sabotage(int how)
{
    s_sabotage = how;
}

/* ------------------------------------------------------ the commands */

/* everything a command's verdicts are made from */
typedef struct BcKey {
    uint32_t mesh, first, last;
    uint8_t clip, prog, rejects, how;
    uint64_t serial;
    RdVisRect r;
    float mem[8][4]; /* VU memory 16..23 */
} BcKey;

typedef struct BcCmd {
    BcKey key;
    uint32_t bits;               /* its batches' verdicts, in the picture's bytes */
    uint32_t cmd[2];             /* the command: its payload's place and size */
    uint32_t firstLeft, endLeft; /* the batches left, one past the last */
    uint32_t left, leftIdx;      /* how many, their indices */
    uint32_t gapBatches, gapIdx; /* those left out between them */
    bool narrow, twice;          /* something is left out; two commands of one payload */
    int next;                    /* in its hash chain */
    /* the list, once made in this replay */
    uint32_t *cpu, *share, *batch;
    RhiBuffer buf;
    uint64_t off;
    bool shared;
} BcCmd;

#define HASH 1024u

typedef struct BcPicture {
    BcCmd *c;
    uint32_t n, cap;
    uint8_t *v;
    uint32_t nV, capV;
} BcPicture;

static struct {
    BcPicture pic[2];
    int cur;
    int hash[HASH]; /* the current picture's commands with something left out */
    int forced;     /* the tests', -1 none */
    int env;        /* ICO_RD_CULL_BATCH, -1 not read */
    RdBcCounts last;
    /* the lists' words: blocks that never move in a replay */
    uint32_t **block;
    uint32_t *blockCap, nBlock, atBlock, at;
    RdMeshRec view;
    const RdMeshRec *orig;
    const uint32_t *origBatch;
} s = {.forced = -1, .env = -1};

static bool isOn(void)
{
    if (s.forced >= 0) {
        return s.forced != 0;
    }
    if (s.env < 0) {
        const char *e = getenv("ICO_RD_CULL_BATCH");
        s.env = !(e && (strcmp(e, "0") == 0 || strcmp(e, "off") == 0));
    }
    return s.env != 0;
}

void rd__bc_force(int on)
{
    s.forced = on < 0 ? -1 : on != 0;
}

/* the lists written and the triangles drawn through a gap since the last
   sum: a picture's draws come after its walk */
static uint32_t s_lists, s_gap;

void rd__bc_begin(void)
{
    s_lists += s.last.lists;
    s_gap += s.last.code[0].gapTris + s.last.code[1].gapTris;
    s.cur ^= 1;
    s.pic[s.cur].n = s.pic[s.cur].nV = 0;
    for (uint32_t i = 0; i < HASH; i++) {
        s.hash[i] = -1;
    }
    memset(&s.last, 0, sizeof(s.last));
    s.atBlock = s.at = 0;
}

static uint32_t hashOf(uint32_t off)
{
    return (off * 2654435761u) >> 22; /* HASH's ten bits */
}

static BcCmd *find(const RdCmd *c)
{
    if (c->type != RDC_MESH) {
        return NULL;
    }
    BcPicture *p = &s.pic[s.cur];
    for (int i = s.hash[hashOf(c->u[1])]; i >= 0; i = p->c[i].next) {
        BcCmd *b = &p->c[i];
        if (b->cmd[0] == c->u[1] && b->cmd[1] == c->u[2] && b->key.mesh == c->u[0]) {
            return b->twice ? NULL : b;
        }
    }
    return NULL;
}

static bool grow(void **at, uint32_t *cap, uint32_t need, size_t size)
{
    if (need <= *cap) {
        return true;
    }
    uint32_t n = *cap ? *cap : 256u;
    while (n < need) {
        n *= 2u;
    }
    void *g = realloc(*at, (size_t)n * size);
    if (!g) {
        return false;
    }
    *at = g;
    *cap = n;
    return true;
}

/* whether the native draw leaves a code 32 command to the slow path for its
   place (rd_native.c regionOk: the whole stream's box) */
static bool slowPath(uint32_t id, const RdMeshRec *m, const float (*mem)[4])
{
    RdVisBox b;
    return !rd_native_draw_on() || rd__native_held() || !rd__vis_mesh_box(id, m, &b) ||
           !rd__native_region_proof(&mem[16], &b);
}

/* whether the test takes the command at all (code 32's place apart: slowPath) */
static bool bcTakes(const RdMeshRec *m, const RdVuPayload *p, uint32_t first, uint32_t last)
{
    return isOn() && (p->clip == RD_VU_CLIP_SCISSOR || p->clip == RD_VU_CLIP_REGION) &&
           !m->tiledFrom && first < last && last <= m->batchCount;
}

/* the command's rule (rd__bc_rule); false: nothing of it may be left out */
static bool bcRuleOf(RdBcRule *rule, const RdCmd *c, const RdVuPayload *p, const float (*mem)[4],
                     const RdVisBox *whole, const RdVisRect *r)
{
    return rd__bc_rule(rule, mem, p->clip, p->prog == RD_PROG_PRELIT || p->prog == RD_PROG_LIT,
                       (c->u[3] & RD_VU_PREV) == 0u, r, whole);
}

bool rd__bc_nothing_left(const RdCmd *c, const RdMeshRec *m, const RdVuPayload *p,
                         const float (*mem)[4], uint32_t first, uint32_t last,
                         const RdVisBox *whole, const RdVisBox *bb, const RdVisRect *r)
{
    RdBcRule rule;
    if (!bcTakes(m, p, first, last) ||
        (p->clip == RD_VU_CLIP_REGION && !slowPath(c->u[0], m, mem)) ||
        !bcRuleOf(&rule, c, p, mem, whole, r)) {
        return false;
    }
    for (uint32_t i = first; i < last; i++) {
        if (rd__bc_box(&rule, &bb[i]) == RD_BC_KEEP) {
            return false;
        }
    }
    return true;
}

bool rd__bc_command(const RdCmd *c, const RdMeshRec *m, const RdVuPayload *p, const float (*mem)[4],
                    uint32_t first, uint32_t last, const RdVisBox *whole, const RdVisBox *bb,
                    const RdVisRect *r)
{
    const bool scissor = p->clip == RD_VU_CLIP_SCISSOR;
    if (!bcTakes(m, p, first, last)) {
        return false;
    }
    const double t0 = rd__now_ms();
    if (!scissor && !slowPath(c->u[0], m, mem)) {
        s.last.ms += rd__now_ms() - t0;
        return false;
    }
    BcPicture *now = &s.pic[s.cur];
    const BcPicture *old = &s.pic[s.cur ^ 1];
    const uint32_t nb = last - first;
    if (!grow((void **)&now->c, &now->cap, now->n + 1u, sizeof(BcCmd)) ||
        !grow((void **)&now->v, &now->capV, now->nV + nb, 1u)) {
        return false; /* drawn whole */
    }
    BcCmd *b = &now->c[now->n];
    memset(b, 0, sizeof(*b));
    b->key.mesh = c->u[0];
    b->key.first = first;
    b->key.last = last;
    b->key.clip = p->clip;
    b->key.prog = p->prog;
    b->key.rejects = (c->u[3] & RD_VU_PREV) == 0u;
    b->key.how = (uint8_t)s_sabotage;
    b->key.serial = m->streamSerial;
    b->key.r = *r;
    memcpy(b->key.mem, &mem[16], sizeof(b->key.mem));
    b->bits = now->nV;
    b->cmd[0] = c->u[1];
    b->cmd[1] = c->u[2];
    uint8_t *v = now->v + now->nV;
    if (now->n < old->n && memcmp(&old->c[now->n].key, &b->key, sizeof(b->key)) == 0) {
        memcpy(v, old->v + old->c[now->n].bits, nb);
        s.last.kept++;
    } else {
        RdBcRule rule;
        if (bcRuleOf(&rule, c, p, mem, whole, r)) {
            for (uint32_t i = 0; i < nb; i++) {
                v[i] = (uint8_t)rd__bc_box(&rule, &bb[first + i]);
            }
            s.last.boxes += nb;
        } else {
            memset(v, RD_BC_KEEP, nb);
        }
    }
    now->nV += nb;
    RdBcCode *n = &s.last.code[scissor ? 0 : 1];
    n->cmds++;
    b->firstLeft = last;
    for (uint32_t i = 0; i < nb; i++) {
        const uint32_t idx = m->batches[first + i].indexCount;
        n->batches[v[i]]++;
        n->tris[v[i]] += idx / 3u;
        if (v[i] == RD_BC_KEEP) {
            b->firstLeft = b->left ? b->firstLeft : first + i;
            b->endLeft = first + i + 1u;
            b->left++;
            b->leftIdx += idx;
        }
    }
    for (uint32_t i = b->firstLeft; i < b->endLeft; i++) {
        if (v[i - first] != RD_BC_KEEP) {
            b->gapBatches++;
            b->gapIdx += m->batches[i].indexCount;
        }
    }
    b->narrow = b->left != 0u && b->left != nb;
    n->out += b->left == 0u;
    if (b->narrow) {
        const uint32_t h = hashOf(b->cmd[0]);
        for (int i = s.hash[h]; i >= 0; i = now->c[i].next) {
            if (now->c[i].cmd[0] == b->cmd[0]) {
                now->c[i].twice = b->twice = true;
            }
        }
        b->next = s.hash[h];
        s.hash[h] = (int)now->n;
    }
    const bool out = b->left == 0u;
    now->n++;
    s.last.ms += rd__now_ms() - t0;
    return out;
}

void rd__bc_range(const RdCmd *c, RdVuPayload *p)
{
    const BcCmd *b = find(c);
    if (b) {
        p->firstBatch = b->firstLeft;
        p->batchCount = b->endLeft - b->firstLeft;
    }
}

uint64_t rd__bc_ring_bytes(const RdCmd *c)
{
    const BcCmd *b = find(c);
    return b && b->gapBatches ? (uint64_t)b->leftIdx * 8u + 32u : 0u;
}

/* n words that stay where they are until the next walk; NULL without
   memory */
static uint32_t *words(uint32_t n)
{
    while (s.atBlock < s.nBlock && s.blockCap[s.atBlock] - s.at < n) {
        s.atBlock++;
        s.at = 0;
    }
    if (s.atBlock == s.nBlock) {
        const uint32_t cap = n > 65536u ? n : 65536u;
        uint32_t **g = realloc(s.block, (size_t)(s.nBlock + 1u) * sizeof(*g));
        s.block = g ? g : s.block;
        uint32_t *k = g ? realloc(s.blockCap, (size_t)(s.nBlock + 1u) * sizeof(*k)) : NULL;
        s.blockCap = k ? k : s.blockCap;
        uint32_t *w = k ? malloc((size_t)cap * 4u) : NULL;
        if (!w) {
            return NULL;
        }
        s.block[s.nBlock] = w;
        s.blockCap[s.nBlock++] = cap;
        s.at = 0;
    }
    uint32_t *w = s.block[s.atBlock] + s.at;
    s.at += n;
    return w;
}

#define REC_WORDS ((uint32_t)(sizeof(RdVuBatchRec) / 4u))

/* the lists of b's batches left, on the CPU: the list, its shared twin, the
   batches' records, their numbers in the mesh and their shared counts */
static bool pack(BcCmd *b, const RdMeshRec *m, bool shared)
{
    uint32_t *w = words(b->leftIdx * (shared ? 2u : 1u) + b->left * (REC_WORDS + 2u));
    if (!w) {
        return false;
    }
    b->cpu = w;
    b->batch = w + b->leftIdx * (shared ? 2u : 1u);
    b->share = b->batch + b->left * (REC_WORDS + 1u);
    RdVuBatchRec *rec = (RdVuBatchRec *)(void *)(b->batch + b->left);
    const uint8_t *v = s.pic[s.cur].v + b->bits;
    uint32_t at = 0, k = 0;
    for (uint32_t i = b->firstLeft; i < b->endLeft; i++) {
        if (v[i - b->key.first] != RD_BC_KEEP) {
            continue;
        }
        const RdVuBatchRec *o = &m->batches[i];
        memcpy(w + at, m->index + o->firstIndex, (size_t)o->indexCount * 4u);
        if (shared) {
            memcpy(w + b->leftIdx + at, m->indexShared + o->firstIndex, (size_t)o->indexCount * 4u);
            b->share[k] = m->shareUnique[i];
        }
        rec[k] = *o;
        rec[k].firstIndex = at;
        b->batch[k++] = i;
        at += o->indexCount;
    }
    b->shared = shared;
    b->buf.id = 0;
    return true;
}

RdMeshRec *rd__bc_view(const RdCmd *c, RdMeshRec *m, bool may, bool shared, RhiBuffer *buf,
                       uint64_t *off, uint32_t *n)
{
    BcCmd *b = find(c);
    if (!b || !b->gapBatches || b->key.serial != m->streamSerial) {
        return NULL;
    }
    shared = shared && m->indexShared && m->shareUnique;
    const RhiBuffer ring = g_rd.ring[rd__ring_slot()];
    if (may && (!b->cpu || (shared && !b->shared)) && !pack(b, m, shared)) {
        b->cpu = NULL;
    }
    if (may && b->cpu && b->buf.id != ring.id) {
        /* this replay's first draw of it, or the ring grew since */
        const uint64_t bytes = (uint64_t)b->leftIdx * (b->shared ? 8u : 4u);
        b->off = rd__ring_alloc(bytes, 16);
        if (b->off != ~0ull) {
            memcpy(g_rd.ringMap[rd__ring_slot()] + b->off, b->cpu, bytes);
            g_rdPerf.uploadStreamBytes += bytes;
            b->buf = ring;
            s.last.lists++;
        }
    }
    if (!may || !b->cpu || b->buf.id != ring.id) {
        RdBcCode *k = &s.last.code[b->key.clip == RD_VU_CLIP_SCISSOR ? 0 : 1];
        k->gapBatches += b->gapBatches;
        k->gapTris += b->gapIdx / 3u;
        return NULL;
    }
    s.view = *m;
    s.view.index = b->cpu;
    s.view.indexShared = b->shared ? b->cpu + b->leftIdx : NULL;
    s.view.shareUnique = b->shared ? b->share : NULL;
    s.view.batches = (RdVuBatchRec *)(void *)(b->batch + b->left);
    s.view.batchCount = b->left;
    s.view.indexCount = b->leftIdx;
    s.orig = m;
    s.origBatch = b->batch;
    *buf = b->buf;
    *off = b->off;
    *n = b->left;
    return &s.view;
}

void rd__bc_orig(const RdMeshRec **m, uint32_t *b)
{
    if (*m == &s.view && *b < s.view.batchCount) {
        *b = s.origBatch[*b];
        *m = s.orig;
    }
}

/* ------------------------------------------------------------ the line */

void rd__bc_counts(RdBcCounts *out)
{
    *out = s.last;
}

/* the walks' sums since the last line: the render thread adds, any takes */
typedef struct BcSum {
    uint64_t walks, us, boxes, kept, lists, gap;
    uint64_t cmds[2], out[2], batches[2][RD_BC_VERDICTS], tris[2][RD_BC_VERDICTS];
} BcSum;

static BcSum s_sum;

#define ADD(x, v) (void)__atomic_fetch_add(&(x), (uint64_t)(v), __ATOMIC_RELAXED)

void rd__bc_end(void)
{
    const RdBcCounts *l = &s.last;
    ADD(s_sum.walks, 1u);
    ADD(s_sum.us, l->ms > 0.0 ? l->ms * 1000.0 + 0.5 : 0.0);
    ADD(s_sum.boxes, l->boxes);
    ADD(s_sum.kept, l->kept);
    ADD(s_sum.lists, s_lists);
    ADD(s_sum.gap, s_gap);
    s_lists = s_gap = 0;
    for (int k = 0; k < 2; k++) {
        ADD(s_sum.cmds[k], l->code[k].cmds);
        ADD(s_sum.out[k], l->code[k].out);
        for (int v = 0; v < RD_BC_VERDICTS; v++) {
            ADD(s_sum.batches[k][v], l->code[k].batches[v]);
            ADD(s_sum.tris[k][v], l->code[k].tris[v]);
        }
    }
}

static size_t put(size_t cap, size_t at, int n)
{
    return n < 0 ? at : at + (size_t)n < cap ? at + (size_t)n : cap - 1u;
}

size_t rd__bc_text(char *out, size_t cap)
{
    BcSum t;
    uint64_t *a = (uint64_t *)(void *)&s_sum, *b = (uint64_t *)(void *)&t;
    for (size_t i = 0; i < sizeof(t) / sizeof(uint64_t); i++) {
        b[i] = __atomic_exchange_n(&a[i], 0u, __ATOMIC_RELAXED);
    }
    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if (!t.walks) {
        return put(cap, 0, snprintf(out, cap, "batch cull: no picture tested in the block"));
    }
    const double w = (double)t.walks;
    size_t at =
        put(cap, 0,
            snprintf(out, cap,
                     "batch cull: %.3f ms a picture over %llu pictures (%.0f boxes worked "
                     "out, %.1f of %.1f commands as the picture before)",
                     (double)t.us / 1000.0 / w, (unsigned long long)t.walks, (double)t.boxes / w,
                     (double)t.kept / w, (double)(t.cmds[0] + t.cmds[1]) / w));
    static const char *const name[2] = {"code 36 a picture", "code 32 on the slow path"};
    for (int k = 0; k < 2; k++) {
        uint64_t nb = 0, nt = 0;
        for (int v = 0; v < RD_BC_VERDICTS; v++) {
            nb += t.batches[k][v];
            nt += t.tris[k][v];
        }
        at = put(cap, at,
                 snprintf(out + at, cap - at,
                          "; %s: %.1f commands, %.1f of them left out whole, %.1f of %.1f batches "
                          "and %.0f of %.0f triangles left, %.0f past %s, %.0f beside the picture",
                          name[k], (double)t.cmds[k] / w, (double)t.out[k] / w,
                          (double)t.batches[k][RD_BC_KEEP] / w, (double)nb / w,
                          (double)t.tris[k][RD_BC_KEEP] / w, (double)nt / w,
                          (double)t.tris[k][k ? RD_BC_BEHIND : RD_BC_CLIP] / w,
                          k ? "the eye" : "a clip plane", (double)t.tris[k][RD_BC_BESIDE] / w));
    }
    return put(cap, at,
               snprintf(out + at, cap - at,
                        "; %.1f lists written, %.0f triangles drawn through a gap",
                        (double)t.lists / w, (double)t.gap / w));
}
