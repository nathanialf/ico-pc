/* rd_plain_ab.c: the plain path's evaluator against the GPU's record under
 * ICO_RD_PLAIN_AB=1 (rd_plain_ab.h says what is checked). */
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_plain_ab.h"
#include "rd_plain_eval.h"
#include "rd_plain_tri.h"
#include "rd_rc_words.h"  /* RD_RC_DEFAULT_WORDS: the check's start line */
#include "rd_vu_record.h" /* rd__vu_record_name: the check's line */

/* an entry copied for the readback: its vertices' three planes (count
   texels each) from rbAt, then slot A's three planes and slot B's (kicks
   texels each), then slot C's plane 0 when ticks (kicks texels); its CPU
   words at cpuAt (vertices) and triAt (triangles) */
typedef struct AbCopy {
    uint64_t rbAt;
    uint32_t count, kicks, cpuAt, triAt;
    uint8_t ticks;
    char mesh[24];
    /* the record's texels copied (the in-play check's second read): the
       vertices' first, slots A, B and C's (C ~0: none) */
    uint64_t srcV, srcA, srcB, srcC;
} AbCopy;

typedef struct AbSlot {
    uint32_t replay; /* g_rd.replayCounter of the copies (0: none) */
    AbCopy *copies;
    uint32_t n, cap;
    uint32_t (*cpu)[RD_PLAIN_REC_WORDS];
    uint32_t nCpu, capCpu;
    RdPlainTri *tri;
    uint32_t nTri, capTri;
    RhiBuffer rb;
    uint64_t rbBytes, used;
    /* the in-play check (the end of the file): this slot's copies are a
       check's, its record buffer and plane, the second read's half of rb */
    uint8_t check, again;
    uint32_t checkNo;
    RhiBuffer rec;
    uint64_t plane, half;
} AbSlot;

static struct {
    int on; /* -1 not read, 0, 1 */
    AbSlot slot[RHI_FRAMES_IN_FLIGHT];
    RdPlainDiff d;
    RdPlainTriDiff t;
    uint64_t entries, pictures, unread;
    RdPlainVtx *vtx; /* one entry's vertices while its words are made */
    uint32_t vtxCap;
} s_ab = {.on = -1};

bool rd_plain_ab_on(void)
{
    if (s_ab.on < 0) {
        const char *e = getenv("ICO_RD_PLAIN_AB");
        s_ab.on = e != NULL && strcmp(e, "1") == 0 ? 1 : 0;
        if (s_ab.on) {
            rd__log(
                "plain path A/B: on (ICO_RD_PLAIN_AB=1, the tests): every prelit vertex and "
                "triangle (slots A, B and C) the pre-pass records evaluated on the CPU and compared with the "
                "record read back after its fence (the gate: %s)",
                RD_PLAIN_EXACT ? "every word the same" : "within the bound");
        }
    }
    return s_ab.on == 1;
}

static bool checkNow(void);
static void judgeCheck(AbSlot *s, const uint32_t *m);
static void copyOne(RhiCommandList cl, const AbSlot *s, const AbCopy *k, uint64_t to);
static bool checkFake(bool again);

/* the slot's copies judged (their frame done) */
static void judgeSlot(AbSlot *s)
{
    if (s->n == 0u || !s->rb.id) {
        s->n = s->nCpu = s->nTri = 0;
        return;
    }
    const uint32_t *m = rhi_map_buffer(s->rb);
    if (m == NULL) {
        s_ab.unread += s->n;
        s->n = s->nCpu = s->nTri = 0;
        return;
    }
    if (s->check) {
        judgeCheck(s, m);
        rhi_unmap_buffer(s->rb);
        s->n = s->nCpu = s->nTri = 0;
        s->check = s->again = 0;
        return;
    }
    s_ab.pictures++;
    for (uint32_t c = 0; c < s->n; c++) {
        const AbCopy *k = &s->copies[c];
        const uint32_t *p0 = m + k->rbAt / 4u;
        const uint32_t *p1 = p0 + (uint64_t)k->count * 4u;
        const uint32_t *p2 = p1 + (uint64_t)k->count * 4u;
        s_ab.entries++;
        for (uint32_t i = 0; i < k->count; i++) {
            uint32_t gpu[RD_PLAIN_REC_WORDS];
            memcpy(gpu, p0 + (uint64_t)i * 4u, 16);
            memcpy(gpu + 4, p1 + (uint64_t)i * 4u, 16);
            memcpy(gpu + 8, p2 + (uint64_t)i * 4u, 16);
            char what[64];
            snprintf(what, sizeof(what), "replay %u, mesh %.23s, vertex %u", s->replay, k->mesh, i);
            (void)rd_plain_compare(s->cpu[k->cpuAt + i], gpu, what, &s_ab.d);
        }
        /* slot A's planes, then slot B's, kicks texels each */
        const uint32_t *a0 = p2 + (uint64_t)k->count * 4u;
        const uint64_t kw = (uint64_t)k->kicks * 4u;
        const uint32_t *b0 = a0 + 3u * kw;
        const uint32_t *c0 = b0 + 3u * kw;
        for (uint32_t j = 0; j < k->kicks; j++) {
            uint32_t ga[RD_PLAIN_REC_WORDS], gb[RD_PLAIN_REC_WORDS], gc[2] = {0u, 0u};
            if (k->ticks) {
                memcpy(gc, c0 + (uint64_t)j * 4u, 8);
            }
            for (uint32_t p = 0; p < 3u; p++) {
                memcpy(ga + 4u * p, a0 + p * kw + (uint64_t)j * 4u, 16);
                memcpy(gb + 4u * p, b0 + p * kw + (uint64_t)j * 4u, 16);
            }
            char what[64];
            snprintf(what, sizeof(what), "replay %u, mesh %.23s, kick %u", s->replay, k->mesh,
                     j + 2u);
            (void)rd_plain_tri_compare(&s->tri[k->triAt + j], ga, gb, k->ticks ? gc : NULL, what,
                                       &s_ab.t);
        }
    }
    rhi_unmap_buffer(s->rb);
    s->n = s->nCpu = s->nTri = 0;
}

/* *p holds at least n elements of size bytes (false: it could not grow) */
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

void rd__plain_ab_slot_begin(uint32_t slot, uint32_t vertices)
{
    if ((!rd_plain_ab_on() && !checkNow()) || slot >= RHI_FRAMES_IN_FLIGHT) {
        return;
    }
    AbSlot *s = &s_ab.slot[slot];
    judgeSlot(s);
    s->replay = g_rd.replayCounter;
    s->used = 0;
    s->check = checkNow() ? 1u : 0u;
    s->again = 0;
    /* a vertex's 48 bytes, and at most one triangle's slots a vertex (A
       and B 48 bytes each, C 16); the check's second read as much again */
    const uint64_t bytes = (uint64_t)vertices * 160u * (s->check ? 2u : 1u);
    if (bytes > s->rbBytes) {
        if (s->rb.id) {
            rhi_destroy_buffer(s->rb);
        }
        uint64_t size = 65536u;
        while (size < bytes) {
            size *= 2u;
        }
        s->rb = rhi_create_buffer(&(RhiBufferDesc){size, RHI_BUF_COPY_DST | RHI_BUF_READBACK,
                                                   RHI_MEM_READBACK, "rd plain path A/B"});
        s->rbBytes = s->rb.id ? size : 0u;
        if (!s->rb.id) {
            rd__log("plain path A/B: the readback buffer (%llu bytes) could not be made: this "
                    "replay is not compared",
                    (unsigned long long)size);
        }
    }
    s->half = s->check ? s->rbBytes / 2u : 0u;
    (void)grow((void **)&s->cpu, &s->capCpu, vertices, sizeof(*s->cpu));
    (void)grow((void **)&s->tri, &s->capTri, vertices, sizeof(*s->tri));
}

void rd__plain_ab_copy(RhiCommandList cl, uint32_t slot, RhiBuffer rec, uint64_t plane,
                       const RdPlainAbEntry *e)
{
    if ((!rd_plain_ab_on() && !checkNow()) || slot >= RHI_FRAMES_IN_FLIGHT || !rec.id ||
        e->count < 3u) {
        return;
    }
    AbSlot *s = &s_ab.slot[slot];
    /* the window (the check's sample): vertices [w0, w0 + count) */
    const uint32_t w0 = e->take >= 3u && e->first + e->take <= e->count ? e->first : 0u;
    const uint32_t count = e->take >= 3u && e->first + e->take <= e->count ? e->take : e->count;
    const uint32_t kicks = count - 2u;
    const bool ticks = e->slotC != ~0u;
    const uint64_t bytes = (uint64_t)count * 48u + (uint64_t)kicks * (ticks ? 112u : 96u);
    const uint64_t room = s->half ? s->half : s->rbBytes;
    if (!s->rb.id || s->used + bytes > room || (uint64_t)s->nCpu + count > s->capCpu ||
        (uint64_t)s->nTri + kicks > s->capTri || s->replay != g_rd.replayCounter ||
        !grow((void **)&s->copies, &s->cap, s->n + 1u, sizeof(*s->copies)) ||
        !grow((void **)&s_ab.vtx, &s_ab.vtxCap, count, sizeof(*s_ab.vtx))) {
        s_ab.unread++;
        return;
    }
    AbCopy *k = &s->copies[s->n++];
    k->rbAt = s->used;
    k->count = count;
    k->kicks = kicks;
    k->cpuAt = s->nCpu;
    k->triAt = s->nTri;
    k->ticks = ticks ? 1u : 0u;
    snprintf(k->mesh, sizeof(k->mesh), "%s", e->mesh != NULL ? e->mesh : "?");
    /* the CPU's words, in round to nearest (the shader's), the caller's
       mode put back */
    const int mode = fegetround();
    if (mode != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    const IcoVuCB *cb = e->cb;
    const uint32_t clip = cb->draw[2] & ICO_VU_CLIP_MASK;
    for (uint32_t id = 0; id < count; id++) {
        rd_plain_prelit_vertex(cb, e->stream, e->streamQw, cb->rec[2] + w0 + id, clip,
                               &s_ab.vtx[id]);
        rd_plain_record_words(&s_ab.vtx[id], s->cpu[s->nCpu + id]);
    }
    const RdPlainTriIn in = {cb, e->fr, e->bones, e->stream, e->streamQw, e->zeroWord, NULL, 0, 0};
    for (uint32_t j = 0; j < kicks; j++) {
        rd_plain_tri(&in, cb->rec[2] + w0 + 2u + j, &s_ab.vtx[j], &s_ab.vtx[j + 1u],
                     &s_ab.vtx[j + 2u], &s->tri[s->nTri + j]);
    }
    if (mode != FE_TONEAREST) {
        fesetround(mode);
    }
    s->nCpu += count;
    s->nTri += kicks;
    k->srcV = (uint64_t)e->base + w0;
    k->srcA = (uint64_t)e->slotA + w0;
    k->srcB = (uint64_t)e->slotB + w0;
    k->srcC = ticks ? (uint64_t)e->slotC + w0 : ~0ull;
    s->rec = rec;
    s->plane = plane;
    copyOne(cl, s, k, 0u);
    s->used += bytes;
}

void rd__plain_ab_shutdown(void)
{
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        AbSlot *s = &s_ab.slot[i];
        if (s->rb.id) {
            rhi_destroy_buffer(s->rb);
        }
        free(s->copies);
        free(s->cpu);
        free(s->tri);
        memset(s, 0, sizeof(*s));
    }
    free(s_ab.vtx);
    s_ab.vtx = NULL;
    s_ab.vtxCap = 0;
}

int rd_plain_ab_stats_text(char *out, size_t cap)
{
    if (!rd_plain_ab_on()) {
        return snprintf(out, cap, "plain path A/B: not run");
    }
    if (g_rd.hasDevice) {
        rhi_wait_idle();
        for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
            judgeSlot(&s_ab.slot[i]);
        }
    }
    const RdPlainDiff *d = &s_ab.d;
    const RdPlainTriDiff *t = &s_ab.t;
    const bool pass = rd_plain_gate_pass(d) && rd_plain_tri_gate_pass(t);
    const char *first = d->first[0] ? d->first : t->first;
    return snprintf(
        out, cap,
        "plain path A/B: %llu prelit vertices of %llu entries over %llu pictures compared with "
        "the GPU's record: %llu of %llu words differ (h %llu, p %llu, Z %llu, RGBA %llu, STQ "
        "%llu, flags %llu); %llu vertices within the bound (GS X and Y at most %u/16 px apart, "
        "colours at most %u levels), %llu past it; %llu triangles (%llu by the region rule's cut "
        "path, %llu under the tick cameras) "
        "compared with slots A, B and C: %llu of %llu words differ (flags %llu, anchor RGBA %llu, "
        "r %llu, x1 %llu, y1 %llu, a1 %llu, x0 %llu, y0 %llu, slot C %llu); %llu triangles within the bound, %llu past it; %llu entries not compared; the "
        "gate (RD_PLAIN_EXACT %d: %s): %s%s%s",
        (unsigned long long)d->vertices, (unsigned long long)s_ab.entries,
        (unsigned long long)s_ab.pictures, (unsigned long long)d->differ,
        (unsigned long long)d->words, (unsigned long long)d->field[RD_PLAIN_F_H],
        (unsigned long long)d->field[RD_PLAIN_F_P], (unsigned long long)d->field[RD_PLAIN_F_Z],
        (unsigned long long)d->field[RD_PLAIN_F_RGBA], (unsigned long long)d->field[RD_PLAIN_F_STQ],
        (unsigned long long)d->field[RD_PLAIN_F_FLAGS], (unsigned long long)d->within, d->xyMax,
        d->rgbaMax, (unsigned long long)d->past, (unsigned long long)t->triangles,
        (unsigned long long)t->cut, (unsigned long long)t->ticked, (unsigned long long)t->differ,
        (unsigned long long)t->words, (unsigned long long)t->field[RD_PLAIN_T_FLAGS],
        (unsigned long long)t->field[RD_PLAIN_T_RGBA], (unsigned long long)t->field[RD_PLAIN_T_R],
        (unsigned long long)t->field[RD_PLAIN_T_X1], (unsigned long long)t->field[RD_PLAIN_T_Y1],
        (unsigned long long)t->field[RD_PLAIN_T_A1], (unsigned long long)t->field[RD_PLAIN_T_X0],
        (unsigned long long)t->field[RD_PLAIN_T_Y0], (unsigned long long)t->field[RD_PLAIN_T_C],
        (unsigned long long)t->within, (unsigned long long)t->past, (unsigned long long)s_ab.unread,
        RD_PLAIN_EXACT, RD_PLAIN_EXACT ? "every word the same" : "within the bound",
        pass ? "pass" : "fail", first[0] ? "; first: " : "", first);
}

/* copy k's texels of the slot's record into its readback buffer at
   k->rbAt + to: the vertices' three planes, slots A's and B's, C's plane 0 */
static void copyOne(RhiCommandList cl, const AbSlot *s, const AbCopy *k, uint64_t to)
{
    const RhiBuffer rec = s->rec;
    const uint64_t plane = s->plane;
    const uint64_t pb = (uint64_t)k->count * 16u, tb = (uint64_t)k->kicks * 16u;
    const uint64_t base = k->rbAt + to;
    /* the tests' ICO_RD_FAKE_RECORD_CHECK=first (=again): the first
       (second) read's vertices a record slot on, as a wrong record (a
       record changed after its passes) would read */
    const uint64_t shift = checkFake(to != 0u) && k->srcV + k->count < plane ? 1u : 0u;
    for (uint32_t p = 0; p < 3u; p++) {
        rhi_cmd_copy_buffer(cl, rec, ((uint64_t)p * plane + k->srcV + shift) * 16u, s->rb,
                            base + p * pb, pb);
    }
    const uint64_t at = base + 3u * pb;
    for (uint32_t p = 0; p < 3u; p++) {
        rhi_cmd_copy_buffer(cl, rec, ((uint64_t)p * plane + k->srcA) * 16u, s->rb, at + p * tb, tb);
        rhi_cmd_copy_buffer(cl, rec, ((uint64_t)p * plane + k->srcB) * 16u, s->rb,
                            at + (3u + p) * tb, tb);
    }
    if (k->ticks) {
        rhi_cmd_copy_buffer(cl, rec, k->srcC * 16u, s->rb, at + 6u * tb, tb);
    }
}

/* ------------------------------------------------ the in-play record check
 * (rd_plain_ab.h): on in a release candidate, or as ICO_RD_RECORD_CHECK
 * says; at most RD_REC_CHECK_PICTURES pictures, each a few windows of the
 * prelit commands' record copied twice (after the record passes, at the
 * replay's end) and judged when its frame slot comes round */
static struct {
    int on;        /* -1 not read, 0, 1 */
    uint32_t from; /* the first replay checked (0: not yet set) */
    uint32_t every, done, next;
    bool now; /* this replay is a checked one */
} s_chk = {.on = -1};

static bool checkNow(void)
{
    return s_chk.now;
}

static bool checkFake(bool again)
{
    static int fake = -1; /* 0 none, 1 first, 2 again */
    if (fake < 0) {
        const char *e = getenv("ICO_RD_FAKE_RECORD_CHECK");
        fake = e == NULL ? 0 : strcmp(e, "first") == 0 ? 1 : strcmp(e, "again") == 0 ? 2 : 0;
        if (fake) {
            rd__log("VU record check: ICO_RD_FAKE_RECORD_CHECK=%s (the tests): the %s read's "
                    "vertices taken a record slot on",
                    e, fake == 1 ? "first" : "second");
        }
    }
    return s_chk.on == 1 && fake == (again ? 2 : 1);
}

static bool checkOn(void)
{
    if (s_chk.on < 0) {
        const char *e = getenv("ICO_RD_RECORD_CHECK");
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
        s_chk.on = 1;
#else
        s_chk.on = 0;
#endif
        s_chk.every = RD_REC_CHECK_EVERY;
        if (e != NULL && e[0] != '\0') {
            const int n = atoi(e);
            s_chk.on = n > 0 ? 1 : 0;
            s_chk.every = n > 0 ? (uint32_t)n : RD_REC_CHECK_EVERY;
        }
        if (rd_plain_ab_on()) {
            s_chk.on = 0; /* the tests' whole A/B instead */
        }
        if (s_chk.on) {
            rd__log("VU record check: on (%s): %u pictures, %u replays apart, each up to %u "
                    "windows of %u prelit vertices and their triangles read back after the "
                    "record passes and again at the picture's end, compared with the CPU's "
                    "evaluation (the plain path's) when the frame slot comes round",
                    e != NULL && e[0] != '\0' ? "ICO_RD_RECORD_CHECK" : RD_RC_DEFAULT_WORDS,
                    RD_REC_CHECK_PICTURES, s_chk.every, RD_REC_CHECK_DRAWS, RD_REC_CHECK_TAKE);
        }
    }
    return s_chk.on == 1;
}

bool rd__plain_check_take(uint32_t slot)
{
    if (slot < RHI_FRAMES_IN_FLIGHT && s_ab.slot[slot].check) {
        judgeSlot(&s_ab.slot[slot]); /* its fence passed (rd__wait_frame) */
    }
    s_chk.now = false;
    if (!checkOn()) {
        return false;
    }
    const uint32_t r = g_rd.replayCounter;
    if (s_chk.from == 0u) {
        /* under the env the first replay with a pass T, else
           RD_REC_CHECK_FROM after it */
        const char *e = getenv("ICO_RD_RECORD_CHECK");
        s_chk.from = r + (e != NULL && e[0] != '\0' ? 0u : RD_REC_CHECK_FROM);
        s_chk.from += s_chk.from == 0u ? 1u : 0u;
        s_chk.next = s_chk.from;
    }
    if (r < s_chk.next) {
        return false;
    }
    /* the first RD_REC_CHECK_PICTURES every s_chk.every replays, then one
       every RD_REC_CHECK_LATER for the rest of the run (rd_plain_ab.h) */
    s_chk.next = r + (s_chk.done + 1u >= RD_REC_CHECK_PICTURES ? RD_REC_CHECK_LATER : s_chk.every);
    s_chk.done++;
    s_chk.now = true;
    return true;
}

void rd__plain_check_again(RhiCommandList cl)
{
    if (!s_chk.now) {
        return;
    }
    s_chk.now = false;
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        AbSlot *s = &s_ab.slot[i];
        if (!s->check || s->replay != g_rd.replayCounter || s->n == 0u || !s->rb.id) {
            continue;
        }
        s->checkNo = s_chk.done;
        for (uint32_t c = 0; c < s->n; c++) {
            copyOne(cl, s, &s->copies[c], s->half);
        }
        s->again = 1;
    }
}

/* the check's words: the CPU's against the first read, the first read
   against the second; a line */
static void judgeCheck(AbSlot *s, const uint32_t *m)
{
    RdWordClasses wc;
    memset(&wc, 0, sizeof wc);
    wc.nameA = "CPU";
    wc.nameB = "GPU";
    uint64_t vWords = 0, vDiffer = 0, tWords = 0, tDiffer = 0, vertices = 0, triangles = 0;
    uint64_t moved = 0, words = 0;
    char movedFirst[160] = "";
    char first[200] = "";
    /* the area's sign from the record's corners (GS units, vu_ftoi4 of
       p.x and p.y: what the zero-area rule and the rasterizer take), the
       GPU's words against the CPU's */
    uint64_t areaApart = 0, areaZero = 0;
    char areaFirst[200] = "";
    for (uint32_t c = 0; c < s->n; c++) {
        const AbCopy *k = &s->copies[c];
        const uint32_t *p0 = m + k->rbAt / 4u;
        const uint32_t *p1 = p0 + (uint64_t)k->count * 4u;
        const uint32_t *p2 = p1 + (uint64_t)k->count * 4u;
        for (uint32_t i = 0; i < k->count; i++) {
            uint32_t gpu[RD_PLAIN_REC_WORDS];
            memcpy(gpu, p0 + (uint64_t)i * 4u, 16);
            memcpy(gpu + 4, p1 + (uint64_t)i * 4u, 16);
            memcpy(gpu + 8, p2 + (uint64_t)i * 4u, 16);
            char what[96];
            snprintf(what, sizeof(what), "mesh %.23s, record slot %llu", k->mesh,
                     (unsigned long long)(k->srcV + i));
            const uint32_t *cpu = s->cpu[k->cpuAt + i];
            vertices++;
            for (uint32_t w = 0; w < RD_PLAIN_REC_WORDS; w++) {
                vWords++;
                vDiffer += cpu[w] != gpu[w];
                if (cpu[w] != gpu[w] && first[0] == '\0') {
                    snprintf(first, sizeof first, "%s word %u: CPU 0x%08X, GPU 0x%08X", what, w,
                             cpu[w], gpu[w]);
                }
                rd__word_note(&wc, cpu[w], gpu[w], rd__word_group_vertex(w), w, what);
            }
        }
        for (uint32_t j = 0; j + 2u < k->count && j < k->kicks; j++) {
            int sg[2];
            int64_t ar[2];
            for (int side = 0; side < 2; side++) {
                int64_t x[3], y[3];
                for (uint32_t q = 0; q < 3u; q++) {
                    const uint32_t *w =
                        side == 0 ? &s->cpu[k->cpuAt + j + q][4] : p1 + (uint64_t)(j + q) * 4u;
                    float fx, fy;
                    memcpy(&fx, &w[0], 4);
                    memcpy(&fy, &w[1], 4);
                    x[q] = rd_plain_ftoi4(fx);
                    y[q] = rd_plain_ftoi4(fy);
                }
                ar[side] = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
                sg[side] = ar[side] > 0 ? 1 : ar[side] < 0 ? -1 : 0;
            }
            if (sg[0] != sg[1]) {
                areaZero += sg[0] == 0 || sg[1] == 0;
                if (areaApart++ == 0u) {
                    snprintf(areaFirst, sizeof areaFirst,
                             "mesh %.23s, the triangle of record slots %llu-%llu: twice its area "
                             "%lld on the CPU, %lld from the GPU's corners",
                             k->mesh, (unsigned long long)(k->srcV + j),
                             (unsigned long long)(k->srcV + j + 2u), (long long)ar[0],
                             (long long)ar[1]);
                }
            }
        }
        const uint32_t *a0 = p2 + (uint64_t)k->count * 4u;
        const uint64_t kw = (uint64_t)k->kicks * 4u;
        const uint32_t *b0 = a0 + 3u * kw;
        const uint32_t *c0 = b0 + 3u * kw;
        for (uint32_t j = 0; j < k->kicks; j++) {
            uint32_t ga[RD_PLAIN_REC_WORDS], gb[RD_PLAIN_REC_WORDS], gc[2] = {0u, 0u};
            if (k->ticks) {
                memcpy(gc, c0 + (uint64_t)j * 4u, 8);
            }
            for (uint32_t p = 0; p < 3u; p++) {
                memcpy(ga + 4u * p, a0 + p * kw + (uint64_t)j * 4u, 16);
                memcpy(gb + 4u * p, b0 + p * kw + (uint64_t)j * 4u, 16);
            }
            char what[96];
            snprintf(what, sizeof(what), "mesh %.23s, slot A %llu", k->mesh,
                     (unsigned long long)(k->srcA + j));
            const RdPlainTri *tri = &s->tri[k->triAt + j];
            triangles++;
            for (uint32_t sl = 0; sl < (k->ticks ? 3u : 2u); sl++) {
                const uint32_t *cw = sl == 0 ? tri->a : sl == 1 ? tri->b : tri->c;
                const uint32_t *gw = sl == 0 ? ga : sl == 1 ? gb : gc;
                for (uint32_t w = 0; w < (sl == 2 ? 2u : RD_PLAIN_REC_WORDS); w++) {
                    tWords++;
                    tDiffer += cw[w] != gw[w];
                    if (cw[w] != gw[w] && first[0] == '\0') {
                        snprintf(first, sizeof first, "%s, slot %c word %u: CPU 0x%08X, GPU 0x%08X",
                                 what, "ABC"[sl], w, cw[w], gw[w]);
                    }
                    rd__word_note(&wc, cw[w], gw[w], rd__word_group_tri(sl, w), w, what);
                }
            }
        }
        /* the second read, word for word */
        const uint64_t n =
            ((uint64_t)k->count * 48u + (uint64_t)k->kicks * (k->ticks ? 112u : 96u)) / 4u;
        const uint32_t *a = m + k->rbAt / 4u, *b = m + (k->rbAt + s->half) / 4u;
        for (uint64_t w = 0; s->again && w < n; w++) {
            words++;
            if (a[w] != b[w]) {
                if (moved++ == 0u) {
                    snprintf(movedFirst, sizeof movedFirst,
                             "; the first change: mesh %.23s, byte %llu of its copy: 0x%08X after "
                             "the record passes, 0x%08X at the end",
                             k->mesh, (unsigned long long)(w * 4u), a[w], b[w]);
                }
            }
        }
    }
    char classes[1024];
    (void)rd__word_classes_text(&wc, classes, sizeof classes);
    char area[520]; /* its text and areaFirst whole */
    snprintf(area, sizeof area,
             "; the area's sign from the record's corners (GS units): %llu of %llu triangles apart "
             "from the CPU's (%llu of them zero on one side)%s%s",
             (unsigned long long)areaApart, (unsigned long long)triangles,
             (unsigned long long)areaZero, areaFirst[0] ? ", the first: " : "", areaFirst);
    /* after the first RD_REC_CHECK_PICTURES: a line only for a picture
       with something apart, a count every RD_REC_CHECK_LATER_SUMMARY */
    if (s->checkNo > RD_REC_CHECK_PICTURES) {
        static uint64_t s_later, s_lines, s_far, s_sign, s_area, s_moved;
        const bool far = wc.cls[0][RD_WC_FAR] + wc.cls[1][RD_WC_FAR] != 0u;
        const bool sign = wc.nearSign[0] + wc.nearSign[1] != 0u;
        s_later++;
        s_far += far;
        s_sign += sign;
        s_area += areaApart != 0u;
        s_moved += moved != 0u;
        if (s_later % RD_REC_CHECK_LATER_SUMMARY == 0u) {
            rd__log("VU record check: %llu later pictures judged (one every %u replays): %llu "
                    "with far words, %llu with a near-zero word of another sign, %llu with a "
                    "triangle's area sign apart, %llu with the record changed after its passes",
                    (unsigned long long)s_later, RD_REC_CHECK_LATER, (unsigned long long)s_far,
                    (unsigned long long)s_sign, (unsigned long long)s_area,
                    (unsigned long long)s_moved);
        }
        if (!(far || sign || areaApart || moved) || s_lines >= RD_REC_CHECK_LATER_LINES) {
            return;
        }
        s_lines++;
    }
    char head[48];
    if (s->checkNo > RD_REC_CHECK_PICTURES) {
        snprintf(head, sizeof head, "%u (later, one every %u replays)", s->checkNo,
                 RD_REC_CHECK_LATER);
    } else {
        snprintf(head, sizeof head, "%u of %u", s->checkNo, RD_REC_CHECK_PICTURES);
    }
    rd__log("VU record check %s (replay %u, record path %s): %llu prelit vertices and "
            "%llu triangles of %u windows read back after the record passes: %llu of %llu vertex "
            "words and %llu of %llu triangle words differ from the CPU's evaluation; read again "
            "at the picture's end: %s%llu of %llu words changed%s; %s%s%s%s",
            head, s->replay, rd__vu_record_name(), (unsigned long long)vertices,
            (unsigned long long)triangles, s->n, (unsigned long long)vDiffer,
            (unsigned long long)vWords, (unsigned long long)tDiffer, (unsigned long long)tWords,
            s->again ? "" : "not read (", (unsigned long long)moved, (unsigned long long)words,
            s->again ? "" : ")", classes, first[0] ? "; the first difference: " : "", first, area);
    if (moved != 0u) {
        rd__log("VU record check %u: the record changed after its passes%s", s->checkNo,
                movedFirst);
    }
}

void rd_plain_check_flush(void)
{
    if (s_chk.on != 1 || !g_rd.hasDevice) {
        return;
    }
    rhi_wait_idle();
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        if (s_ab.slot[i].check) {
            judgeSlot(&s_ab.slot[i]);
        }
    }
}

/* ------------------------------------------- the words' classes
 * (rd_plain_ab.h RdWordClasses) */
int rd__word_group_vertex(uint32_t w)
{
    static const uint8_t g[12] = {RD_WG_POS, RD_WG_POS, RD_WG_POS, RD_WG_W,
                                  RD_WG_POS, RD_WG_POS, RD_WG_Z,   RD_WG_COLOUR,
                                  RD_WG_ST,  RD_WG_ST,  RD_WG_ST,  RD_WG_FLAGS};
    return w < 12u ? g[w] : RD_WG_FLAGS;
}

int rd__word_group_tri(uint32_t slot, uint32_t w)
{
    if (slot == 2u || (slot == 0u && w == 0u)) {
        return RD_WG_TRI_FLAGS;
    }
    return slot == 0u && w == 1u ? RD_WG_TRI_COLOUR : RD_WG_TRI_FLOAT;
}

static int classOf(uint64_t d)
{
    return d == 0u ? RD_WC_SAME : d <= 4u ? RD_WC_NEAR : d <= 255u ? RD_WC_MID : RD_WC_FAR;
}

int rd__word_class(uint32_t a, uint32_t b, int g)
{
    if (a == b) {
        return RD_WC_SAME;
    }
    switch (g) {
    case RD_WG_Z: {
        const int64_t d = (int64_t)(int32_t)a - (int64_t)(int32_t)b;
        return classOf((uint64_t)(d < 0 ? -d : d));
    }
    case RD_WG_COLOUR:
    case RD_WG_TRI_COLOUR: {
        uint32_t most = 0;
        for (int k = 0; k < 4; k++) {
            const int x = (int)((a >> (8 * k)) & 255u), y = (int)((b >> (8 * k)) & 255u);
            const uint32_t d = (uint32_t)(x > y ? x - y : y - x);
            most = d > most ? d : most;
        }
        return most > 64u ? RD_WC_FAR : classOf(most);
    }
    case RD_WG_FLAGS:
    case RD_WG_TRI_FLAGS:
        return RD_WC_FAR;
    default: {
        /* floats: units in the last place between two finite values of
           one sign (both zeros the same) */
        const uint32_t ma = a & 0x7FFFFFFFu, mb = b & 0x7FFFFFFFu;
        if (ma == 0u && mb == 0u) {
            return RD_WC_SAME;
        }
        if (ma >= 0x7F800000u || mb >= 0x7F800000u) {
            return RD_WC_FAR;
        }
        const int k = (a ^ b) >> 31 ? RD_WC_FAR : classOf(ma > mb ? ma - mb : mb - ma);
        if (k == RD_WC_FAR && ma < 0x3C800000u && mb < 0x3C800000u) {
            /* near zero: both under 2^-6, under 2^-14 apart */
            float fa, fb;
            memcpy(&fa, &a, 4);
            memcpy(&fb, &b, 4);
            const float d = fa > fb ? fa - fb : fb - fa;
            return d < 6.103515625e-05f ? RD_WC_ZERO : RD_WC_FAR;
        }
        return k;
    }
    }
}

void rd__word_note(RdWordClasses *c, uint32_t a, uint32_t b, int g, uint32_t word, const char *what)
{
    const int k = rd__word_class(a, b, g);
    const int tri = g >= RD_WG_TRI_FLOAT ? 1 : 0;
    c->cls[tri][k]++;
    if (k == RD_WC_ZERO) {
        c->nearSign[tri] += (a ^ b) >> 31;
        if (c->firstNear[0] == '\0') {
            snprintf(c->firstNear, sizeof c->firstNear, "%s word %u: %s 0x%08X, %s 0x%08X",
                     what ? what : "?", word, c->nameA ? c->nameA : "A", a,
                     c->nameB ? c->nameB : "B", b);
        }
    }
    if (k != RD_WC_FAR) {
        return;
    }
    c->far[g < RD_WG_N && g >= 0 ? g : RD_WG_FLAGS]++;
    if (c->firstFar[0] == '\0') {
        snprintf(c->firstFar, sizeof c->firstFar, "%s word %u: %s 0x%08X, %s 0x%08X",
                 what ? what : "?", word, c->nameA ? c->nameA : "A", a, c->nameB ? c->nameB : "B",
                 b);
    }
}

int rd__word_classes_text(const RdWordClasses *c, char *out, size_t cap)
{
    const uint64_t *v = c->cls[0], *t = c->cls[1], *f = c->far;
    return snprintf(out, cap,
                    "vertex words: %llu the same, %llu 1-4 apart, %llu 5-255, %llu near zero (%llu "
                    "of another sign), %llu far; triangle words: %llu the same, %llu 1-4, %llu "
                    "5-255, %llu near zero (%llu of another sign), %llu far; far by field: "
                    "position %llu, w %llu, Z %llu, colour %llu, STQ %llu, flags %llu, triangle "
                    "floats %llu, triangle colour %llu, triangle flags %llu%s%s%s%s",
                    (unsigned long long)v[0], (unsigned long long)v[1], (unsigned long long)v[2],
                    (unsigned long long)v[3], (unsigned long long)c->nearSign[0],
                    (unsigned long long)v[4], (unsigned long long)t[0], (unsigned long long)t[1],
                    (unsigned long long)t[2], (unsigned long long)t[3],
                    (unsigned long long)c->nearSign[1], (unsigned long long)t[4],
                    (unsigned long long)f[0], (unsigned long long)f[1], (unsigned long long)f[2],
                    (unsigned long long)f[3], (unsigned long long)f[4], (unsigned long long)f[5],
                    (unsigned long long)f[6], (unsigned long long)f[7], (unsigned long long)f[8],
                    c->firstNear[0] ? "; the first near zero: " : "", c->firstNear,
                    c->firstFar[0] ? "; the first far: " : "", c->firstFar);
}

bool rd__plain_ab_reads_record(void)
{
    return rd_plain_ab_on() || checkOn();
}
