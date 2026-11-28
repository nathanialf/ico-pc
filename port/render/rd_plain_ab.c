/* rd_plain_ab.c: the plain path's evaluator against the GPU's record under
 * ICO_RD_PLAIN_AB=1 (rd_plain_ab.h says what is checked). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_plain_ab.h"
#include "rd_plain_eval.h"

/* an entry copied for the readback: its vertices' place in the readback
   buffer (three planes of count texels from rbAt) and in the CPU's words */
typedef struct AbCopy {
    uint64_t rbAt;
    uint32_t count, cpuAt;
    char mesh[24];
} AbCopy;

typedef struct AbSlot {
    uint32_t replay; /* g_rd.replayCounter of the copies (0: none) */
    AbCopy *copies;
    uint32_t n, cap;
    uint32_t (*cpu)[RD_PLAIN_REC_WORDS];
    uint32_t nCpu, capCpu;
    RhiBuffer rb;
    uint64_t rbBytes, used;
} AbSlot;

static struct {
    int on; /* -1 not read, 0, 1 */
    AbSlot slot[RHI_FRAMES_IN_FLIGHT];
    RdPlainDiff d;
    uint64_t entries, pictures, unread;
} s_ab = {.on = -1};

bool rd_plain_ab_on(void)
{
    if (s_ab.on < 0) {
        const char *e = getenv("ICO_RD_PLAIN_AB");
        s_ab.on = e != NULL && strcmp(e, "1") == 0 ? 1 : 0;
        if (s_ab.on) {
            rd__log("plain path A/B: on (ICO_RD_PLAIN_AB=1, the tests): every prelit vertex the "
                    "pre-pass records evaluated on the CPU and compared with the record read back "
                    "after its fence (the gate: %s)",
                    RD_PLAIN_EXACT ? "every word the same" : "within the bound");
        }
    }
    return s_ab.on == 1;
}

/* the slot's copies judged (their frame done) */
static void judgeSlot(AbSlot *s)
{
    if (s->n == 0u || !s->rb.id) {
        s->n = 0;
        s->nCpu = 0;
        return;
    }
    const uint32_t *m = rhi_map_buffer(s->rb);
    if (m == NULL) {
        s_ab.unread += s->n;
        s->n = 0;
        s->nCpu = 0;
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
    }
    rhi_unmap_buffer(s->rb);
    s->n = 0;
    s->nCpu = 0;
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
    const uint64_t bytes = (uint64_t)vertices * 48u;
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
    if (vertices > s->capCpu) {
        uint32_t (*g)[RD_PLAIN_REC_WORDS] = realloc(s->cpu, (size_t)vertices * sizeof(*g));
        if (g != NULL) {
            s->cpu = g;
            s->capCpu = vertices;
        }
    }
}

void rd__plain_ab_copy(RhiCommandList cl, uint32_t slot, RhiBuffer rec, uint64_t plane,
                       uint32_t base, uint32_t count, const struct IcoVuCB *cb,
                       const uint32_t (*stream)[4], uint32_t streamQw, const char *mesh)
{
    if (!rd_plain_ab_on() || slot >= RHI_FRAMES_IN_FLIGHT || !rec.id || count == 0u) {
        return;
    }
    AbSlot *s = &s_ab.slot[slot];
    const uint64_t bytes = (uint64_t)count * 48u;
    if (!s->rb.id || s->used + bytes > s->rbBytes || (uint64_t)s->nCpu + count > s->capCpu ||
        s->replay != g_rd.replayCounter) {
        s_ab.unread++;
        return;
    }
    if (s->n == s->cap) {
        const uint32_t cap = s->cap ? s->cap * 2u : 256u;
        AbCopy *g = realloc(s->copies, (size_t)cap * sizeof(*g));
        if (g == NULL) {
            s_ab.unread++;
            return;
        }
        s->copies = g;
        s->cap = cap;
    }
    AbCopy *k = &s->copies[s->n++];
    k->rbAt = s->used;
    k->count = count;
    k->cpuAt = s->nCpu;
    snprintf(k->mesh, sizeof(k->mesh), "%s", mesh != NULL ? mesh : "?");
    rd_plain_prelit_records(cb, stream, streamQw, count, s->cpu + s->nCpu);
    s->nCpu += count;
    const uint64_t pb = (uint64_t)count * 16u;
    for (uint32_t p = 0; p < 3u; p++) {
        rhi_cmd_copy_buffer(cl, rec, ((uint64_t)p * plane + base) * 16u, s->rb, k->rbAt + p * pb,
                            pb);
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
        memset(s, 0, sizeof(*s));
    }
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
    return snprintf(
        out, cap,
        "plain path A/B: %llu prelit vertices of %llu entries over %llu pictures compared with "
        "the GPU's record: %llu of %llu words differ (h %llu, p %llu, Z %llu, RGBA %llu, STQ "
        "%llu, flags %llu); %llu vertices within the bound (GS X and Y at most %u/16 px apart, "
        "colours at most %u levels), %llu past it; %llu entries not compared; the gate "
        "(RD_PLAIN_EXACT %d: %s): %s%s%s",
        (unsigned long long)d->vertices, (unsigned long long)s_ab.entries,
        (unsigned long long)s_ab.pictures, (unsigned long long)d->differ,
        (unsigned long long)d->words, (unsigned long long)d->field[RD_PLAIN_F_H],
        (unsigned long long)d->field[RD_PLAIN_F_P], (unsigned long long)d->field[RD_PLAIN_F_Z],
        (unsigned long long)d->field[RD_PLAIN_F_RGBA], (unsigned long long)d->field[RD_PLAIN_F_STQ],
        (unsigned long long)d->field[RD_PLAIN_F_FLAGS], (unsigned long long)d->within, d->xyMax,
        d->rgbaMax, (unsigned long long)d->past, (unsigned long long)s_ab.unread, RD_PLAIN_EXACT,
        RD_PLAIN_EXACT ? "every word the same" : "within the bound",
        rd_plain_gate_pass(d) ? "pass" : "fail", d->first[0] ? "; first: " : "", d->first);
}
