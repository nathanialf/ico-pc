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

/* an entry copied for the readback: its vertices' three planes (count
   texels each) from rbAt, then slot A's three planes and slot B's (kicks
   texels each), then slot C's plane 0 when ticks (kicks texels); its CPU
   words at cpuAt (vertices) and triAt (triangles) */
typedef struct AbCopy {
    uint64_t rbAt;
    uint32_t count, kicks, cpuAt, triAt;
    uint8_t ticks;
    char mesh[24];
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
    if (!rd_plain_ab_on() || slot >= RHI_FRAMES_IN_FLIGHT) {
        return;
    }
    AbSlot *s = &s_ab.slot[slot];
    judgeSlot(s);
    s->replay = g_rd.replayCounter;
    s->used = 0;
    /* a vertex's 48 bytes, and at most one triangle's slots a vertex (A
       and B 48 bytes each, C 16) */
    const uint64_t bytes = (uint64_t)vertices * 160u;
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
    (void)grow((void **)&s->cpu, &s->capCpu, vertices, sizeof(*s->cpu));
    (void)grow((void **)&s->tri, &s->capTri, vertices, sizeof(*s->tri));
}

void rd__plain_ab_copy(RhiCommandList cl, uint32_t slot, RhiBuffer rec, uint64_t plane,
                       const RdPlainAbEntry *e)
{
    if (!rd_plain_ab_on() || slot >= RHI_FRAMES_IN_FLIGHT || !rec.id || e->count < 3u) {
        return;
    }
    AbSlot *s = &s_ab.slot[slot];
    const uint32_t kicks = e->count - 2u;
    const bool ticks = e->slotC != ~0u;
    const uint64_t bytes = (uint64_t)e->count * 48u + (uint64_t)kicks * (ticks ? 112u : 96u);
    if (!s->rb.id || s->used + bytes > s->rbBytes || (uint64_t)s->nCpu + e->count > s->capCpu ||
        (uint64_t)s->nTri + kicks > s->capTri || s->replay != g_rd.replayCounter ||
        !grow((void **)&s->copies, &s->cap, s->n + 1u, sizeof(*s->copies)) ||
        !grow((void **)&s_ab.vtx, &s_ab.vtxCap, e->count, sizeof(*s_ab.vtx))) {
        s_ab.unread++;
        return;
    }
    AbCopy *k = &s->copies[s->n++];
    k->rbAt = s->used;
    k->count = e->count;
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
    for (uint32_t id = 0; id < e->count; id++) {
        rd_plain_prelit_vertex(cb, e->stream, e->streamQw, cb->rec[2] + id, clip, &s_ab.vtx[id]);
        rd_plain_record_words(&s_ab.vtx[id], s->cpu[s->nCpu + id]);
    }
    const RdPlainTriIn in = {cb, e->fr, e->bones, e->stream, e->streamQw, e->zeroWord, NULL, 0, 0};
    for (uint32_t j = 0; j < kicks; j++) {
        rd_plain_tri(&in, cb->rec[2] + 2u + j, &s_ab.vtx[j], &s_ab.vtx[j + 1u], &s_ab.vtx[j + 2u],
                     &s->tri[s->nTri + j]);
    }
    if (mode != FE_TONEAREST) {
        fesetround(mode);
    }
    s->nCpu += e->count;
    s->nTri += kicks;
    const uint64_t pb = (uint64_t)e->count * 16u, tb = (uint64_t)kicks * 16u;
    for (uint32_t p = 0; p < 3u; p++) {
        rhi_cmd_copy_buffer(cl, rec, ((uint64_t)p * plane + e->base) * 16u, s->rb, k->rbAt + p * pb,
                            pb);
    }
    const uint64_t at = k->rbAt + 3u * pb;
    for (uint32_t p = 0; p < 3u; p++) {
        rhi_cmd_copy_buffer(cl, rec, ((uint64_t)p * plane + e->slotA) * 16u, s->rb, at + p * tb,
                            tb);
        rhi_cmd_copy_buffer(cl, rec, ((uint64_t)p * plane + e->slotB) * 16u, s->rb,
                            at + (3u + p) * tb, tb);
    }
    if (ticks) {
        rhi_cmd_copy_buffer(cl, rec, (uint64_t)e->slotC * 16u, s->rb, at + 6u * tb, tb);
    }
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
